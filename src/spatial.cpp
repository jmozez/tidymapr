#define USE_FC_LEN_T
#include <Rcpp.h>
#include <R_ext/Lapack.h>
#ifndef FCONE
#define FCONE
#endif
#include <cmath>
#include <vector>
#include <algorithm>
#include <limits>
#include <random>
#ifdef _OPENMP
#include <omp.h>
#endif
using namespace Rcpp;

static inline int tmr_threads(int threads) {
#ifdef _OPENMP
  return threads > 0 ? threads : 1;
#else
  (void) threads;
  return 1;
#endif
}

static inline double hav_m(double lon1, double lat1, double lon2, double lat2) {
  const double r = M_PI / 180.0;
  const double dlon = (lon2 - lon1) * r;
  const double dlat = (lat2 - lat1) * r;
  const double a = std::sin(dlat / 2.0) * std::sin(dlat / 2.0) +
    std::cos(lat1 * r) * std::cos(lat2 * r) *
    std::sin(dlon / 2.0) * std::sin(dlon / 2.0);
  return 6371000.0 * 2.0 * std::atan2(std::sqrt(a), std::sqrt(std::max(0.0, 1.0 - a)));
}

static inline double dist_xy(double x1, double y1, double x2, double y2,
                             bool lonlat) {
  if (lonlat) return hav_m(x1, y1, x2, y2);
  const double dx = x1 - x2, dy = y1 - y2;
  return std::sqrt(dx * dx + dy * dy);
}

// Fisher-Jenks optimal classification of sorted values into k classes
// (minimum within-class sum of squares; Fisher 1958, Jenks 1977). Returns
// the k - 1 inner break values (upper bounds of classes 1 .. k - 1).
// [[Rcpp::export]]
NumericVector geo_jenks_cpp(NumericVector x, int k) {
  const int n = x.size();
  if (k < 2 || n < k) stop("Need at least k values and k >= 2.");
  // Prefix sums for O(1) segment cost
  std::vector<double> s1(n + 1, 0.0), s2(n + 1, 0.0);
  for (int i = 0; i < n; ++i) {
    s1[i + 1] = s1[i] + x[i];
    s2[i + 1] = s2[i] + x[i] * x[i];
  }
  auto ssq = [&](int a, int b) { // segment [a, b] inclusive, 0-based
    const double m = b - a + 1;
    const double s = s1[b + 1] - s1[a];
    return (s2[b + 1] - s2[a]) - s * s / m;
  };
  const double inf = std::numeric_limits<double>::infinity();
  // cost[j][i]: best cost of splitting x[0..i] into j + 1 classes
  std::vector<std::vector<double>> cost(k, std::vector<double>(n, inf));
  std::vector<std::vector<int>> back(k, std::vector<int>(n, 0));
  for (int i = 0; i < n; ++i) cost[0][i] = ssq(0, i);
  for (int j = 1; j < k; ++j) {
    for (int i = j; i < n; ++i) {
      double best = inf;
      int arg = j;
      for (int m = j; m <= i; ++m) { // last class is [m, i]
        const double c = cost[j - 1][m - 1] + ssq(m, i);
        if (c < best) { best = c; arg = m; }
      }
      cost[j][i] = best;
      back[j][i] = arg;
    }
  }
  NumericVector brk(k - 1);
  int i = n - 1;
  for (int j = k - 1; j >= 1; --j) {
    const int m = back[j][i];
    brk[j - 1] = x[m - 1];
    i = m - 1;
  }
  return brk;
}

// Inverse-distance-weighted prediction. A target that coincides with a
// sample takes its value. maxdist <= 0 means no limit.
// [[Rcpp::export]]
NumericVector geo_idw_cpp(NumericVector xs, NumericVector ys, NumericVector zs,
                          NumericVector xp, NumericVector yp, double power,
                          bool lonlat, double maxdist, int threads = 1) {
  const int ns = xs.size(), np = xp.size();
  NumericVector out(np);
  const double *X = xs.begin(), *Y = ys.begin(), *Z = zs.begin();
  const double *PX = xp.begin(), *PY = yp.begin();
  double *O = out.begin();
#ifdef _OPENMP
#pragma omp parallel for num_threads(tmr_threads(threads)) schedule(static)
#endif
  for (int p = 0; p < np; ++p) {
    double num = 0.0, den = 0.0;
    bool exact = false;
    for (int s = 0; s < ns; ++s) {
      const double d = dist_xy(X[s], Y[s], PX[p], PY[p], lonlat);
      if (maxdist > 0 && d > maxdist) continue;
      if (d < 1e-12) { O[p] = Z[s]; exact = true; break; }
      const double w = power == 2.0 ? 1.0 / (d * d) : 1.0 / std::pow(d, power);
      num += w * Z[s];
      den += w;
    }
    if (!exact) O[p] = den > 0 ? num / den : NA_REAL;
  }
  return out;
}

static double vario(double h, int model, double nugget, double psill,
                    double range) {
  if (h <= 0) return 0.0;
  double g;
  if (model == 1) { // exponential
    g = 1.0 - std::exp(-h / range);
  } else if (model == 2) { // spherical
    const double r = h / range;
    g = r >= 1.0 ? 1.0 : 1.5 * r - 0.5 * r * r * r;
  } else { // gaussian
    g = 1.0 - std::exp(-(h * h) / (range * range));
  }
  return nugget + psill * g;
}

// Ordinary kriging with a fitted variogram (model 1 exponential,
// 2 spherical, 3 gaussian; gstat's parameterisation). Solves the full
// system once and returns prediction and kriging variance per target.
// [[Rcpp::export]]
List geo_krige_cpp(NumericVector xs, NumericVector ys, NumericVector zs,
                   NumericVector xp, NumericVector yp, int model,
                   double nugget, double psill, double range, bool lonlat,
                   bool variance = true, int threads = 1,
                   Nullable<NumericVector> err_var = R_NilValue) {
  const int n = xs.size(), np = xp.size();
  const int m = n + 1;
  NumericMatrix A(m, m);
  for (int i = 0; i < n; ++i) {
    for (int j = 0; j < n; ++j) {
      A(i, j) = i == j ? 0.0 :
        vario(dist_xy(xs[i], ys[i], xs[j], ys[j], lonlat), model, nugget, psill, range);
    }
    // Measurement error (Cressie 1993, sec. 3.2.1): known error variance of
    // each observation enters the diagonal as -sigma_i^2, so noisy sites
    // get less weight and the prediction is the error-free surface
    if (err_var.isNotNull()) {
      NumericVector e(err_var);
      A(i, i) = -e[i];
    }
    A(i, n) = 1.0;
    A(n, i) = 1.0;
  }
  A(n, n) = 0.0;
  // Factorise A once (LU with partial pivoting, LAPACK dgetrf), then solve
  // for all targets in blocks with dgetrs (level-3 BLAS). This replaces an
  // explicit inverse: it is faster, more accurate, and scales with an
  // optimised BLAS (OpenBLAS, MKL, Accelerate).
  std::vector<double> lu(static_cast<size_t>(m) * m);
  for (int j = 0; j < m; ++j)
    for (int i = 0; i < m; ++i) lu[static_cast<size_t>(j) * m + i] = A(i, j);
  std::vector<int> ipiv(m);
  int info = 0;
  F77_CALL(dgetrf)(&m, &m, lu.data(), &m, ipiv.data(), &info);
  if (info != 0) stop("Kriging system is singular (duplicate locations?).");
  const char trans = 'N';
  // alpha = A^-1 [z, 0]: each prediction is then b . alpha, O(n) per target
  std::vector<double> alpha(m, 0.0);
  for (int i = 0; i < n; ++i) alpha[i] = zs[i];
  int one = 1;
  F77_CALL(dgetrs)(&trans, &m, &one, lu.data(), &m, ipiv.data(), alpha.data(), &m, &info FCONE);
  NumericVector pred(np), var(np);
  const double *XS = xs.begin(), *YS = ys.begin(), *XP = xp.begin(), *YP = yp.begin();
  double *PR = pred.begin(), *VA = var.begin();
  const int block = 256;
  std::vector<double> B, W;
  for (int p0 = 0; p0 < np; p0 += block) {
    const int k = std::min(block, np - p0);
    B.assign(static_cast<size_t>(m) * k, 0.0);
#ifdef _OPENMP
#pragma omp parallel for num_threads(tmr_threads(threads)) schedule(static)
#endif
    for (int c = 0; c < k; ++c) {
      double *col = &B[static_cast<size_t>(c) * m];
      const int p = p0 + c;
      for (int i = 0; i < n; ++i) {
        col[i] = vario(dist_xy(XS[i], YS[i], XP[p], YP[p], lonlat), model, nugget, psill, range);
      }
      col[n] = 1.0;
      double z = 0.0;
      for (int i = 0; i < m; ++i) z += col[i] * alpha[i];
      PR[p] = z;
    }
    if (variance) {
      // sigma^2 = b' A^-1 b for every target of the block at once
      W = B;
      F77_CALL(dgetrs)(&trans, &m, &k, lu.data(), &m, ipiv.data(), W.data(), &m, &info FCONE);
      for (int c = 0; c < k; ++c) {
        const double *bc = &B[static_cast<size_t>(c) * m], *wc = &W[static_cast<size_t>(c) * m];
        double v = 0.0;
        for (int i = 0; i < m; ++i) v += bc[i] * wc[i];
        VA[p0 + c] = v;
      }
    } else {
      for (int c = 0; c < k; ++c) VA[p0 + c] = NA_REAL;
    }
  }
  return List::create(_["prediction"] = pred, _["variance"] = var);
}

// D8 flow direction on a DEM stored row-major (row 0 at the top). Codes
// follow ESRI / terra: 1 E, 2 SE, 4 S, 8 SW, 16 W, 32 NW, 64 N, 128 NE;
// 0 for a pit or flat cell with no lower neighbour; NA for NA cells.
// [[Rcpp::export]]
IntegerVector geo_d8_cpp(NumericVector z, int nrow, int ncol, double xres,
                         double yres) {
  const int dr[8] = {0, 1, 1, 1, 0, -1, -1, -1};
  const int dc[8] = {1, 1, 0, -1, -1, -1, 0, 1};
  const int code[8] = {1, 2, 4, 8, 16, 32, 64, 128};
  const double diag = std::sqrt(xres * xres + yres * yres);
  IntegerVector out(nrow * ncol);
  for (int r = 0; r < nrow; ++r) {
    for (int c = 0; c < ncol; ++c) {
      const int i = r * ncol + c;
      if (ISNAN(z[i])) { out[i] = NA_INTEGER; continue; }
      double best = 0.0;
      int dir = 0;
      for (int k = 0; k < 8; ++k) {
        const int rr = r + dr[k], cc = c + dc[k];
        if (rr < 0 || rr >= nrow || cc < 0 || cc >= ncol) continue;
        const double zn = z[rr * ncol + cc];
        if (ISNAN(zn)) continue;
        const double len = (dr[k] != 0 && dc[k] != 0) ? diag : (dr[k] != 0 ? yres : xres);
        const double drop = (z[i] - zn) / len;
        if (drop > best) { best = drop; dir = code[k]; }
      }
      out[i] = dir;
    }
  }
  return out;
}

static inline int d8_target(int code, int r, int c, int nrow, int ncol) {
  int dr, dc;
  switch (code) {
  case 1: dr = 0; dc = 1; break;
  case 2: dr = 1; dc = 1; break;
  case 4: dr = 1; dc = 0; break;
  case 8: dr = 1; dc = -1; break;
  case 16: dr = 0; dc = -1; break;
  case 32: dr = -1; dc = -1; break;
  case 64: dr = -1; dc = 0; break;
  case 128: dr = -1; dc = 1; break;
  default: return -1;
  }
  const int rr = r + dr, cc = c + dc;
  if (rr < 0 || rr >= nrow || cc < 0 || cc >= ncol) return -1;
  return rr * ncol + cc;
}

// Flow accumulation (number of upslope cells, including the cell itself)
// from D8 codes, by topological order (Kahn's algorithm), O(n).
// [[Rcpp::export]]
NumericVector geo_flowacc_cpp(IntegerVector dir, int nrow, int ncol,
                              NumericVector weight) {
  const int n = nrow * ncol;
  std::vector<int> to(n, -1), indeg(n, 0);
  for (int r = 0; r < nrow; ++r) {
    for (int c = 0; c < ncol; ++c) {
      const int i = r * ncol + c;
      if (dir[i] == NA_INTEGER) continue;
      const int t = d8_target(dir[i], r, c, nrow, ncol);
      if (t >= 0 && dir[t] != NA_INTEGER) { to[i] = t; indeg[t]++; }
    }
  }
  NumericVector acc(n);
  std::vector<int> queue;
  queue.reserve(n);
  for (int i = 0; i < n; ++i) {
    if (dir[i] == NA_INTEGER) { acc[i] = NA_REAL; continue; }
    acc[i] = weight[i];
    if (indeg[i] == 0) queue.push_back(i);
  }
  for (size_t q = 0; q < queue.size(); ++q) {
    const int i = queue[q];
    const int t = to[i];
    if (t < 0) continue;
    acc[t] += acc[i];
    if (--indeg[t] == 0) queue.push_back(t);
  }
  return acc;
}

// Watershed labels: every cell that drains (by D8) into outlet k gets
// label k (1-based); others get NA.
// [[Rcpp::export]]
IntegerVector geo_watershed_cpp(IntegerVector dir, int nrow, int ncol,
                                IntegerVector outlets) {
  const int n = nrow * ncol;
  std::vector<int> to(n, -1);
  for (int r = 0; r < nrow; ++r) {
    for (int c = 0; c < ncol; ++c) {
      const int i = r * ncol + c;
      if (dir[i] == NA_INTEGER) continue;
      to[i] = d8_target(dir[i], r, c, nrow, ncol);
    }
  }
  // Reverse graph: walk upstream from each outlet
  std::vector<std::vector<int>> from(n);
  for (int i = 0; i < n; ++i) if (to[i] >= 0) from[to[i]].push_back(i);
  IntegerVector lab(n, NA_INTEGER);
  for (int k = 0; k < outlets.size(); ++k) {
    const int o = outlets[k];
    if (o < 0 || o >= n) continue;
    std::vector<int> stack(1, o);
    lab[o] = k + 1;
    while (!stack.empty()) {
      const int i = stack.back();
      stack.pop_back();
      for (int u : from[i]) {
        if (lab[u] == NA_INTEGER) { lab[u] = k + 1; stack.push_back(u); }
      }
    }
  }
  return lab;
}


// k nearest neighbours by great-circle (or planar) distance. Returns a
// 1-based n x k index matrix, nearest first. Partial sort per row: O(n log k).
// [[Rcpp::export]]
IntegerMatrix geo_knn_cpp(NumericVector x, NumericVector y, int k, bool lonlat,
                          int threads = 1) {
  const int n = x.size();
  IntegerMatrix out(n, k);
  const double *X = x.begin(), *Y = y.begin();
#ifdef _OPENMP
#pragma omp parallel for num_threads(tmr_threads(threads)) schedule(dynamic, 64)
#endif
  for (int i = 0; i < n; ++i) {
    std::vector<std::pair<double, int>> d;
    d.reserve(n - 1);
    for (int j = 0; j < n; ++j) {
      if (j == i) continue;
      d.emplace_back(dist_xy(X[i], Y[i], X[j], Y[j], lonlat), j);
    }
    std::partial_sort(d.begin(), d.begin() + k, d.end());
    for (int r = 0; r < k; ++r) out(i, r) = d[r].second + 1;
  }
  return out;
}

// Conditional permutation p-values for local Moran's I (Anselin 1995):
// for site i, its neighbours' values are drawn at random from the other
// n - 1 sites. nb and w are row-major n x kmax (0 = no neighbour). Each
// site gets its own generator seeded from R, so results follow set.seed()
// and do not depend on the number of threads.
// [[Rcpp::export]]
NumericVector geo_lisa_perm_cpp(NumericVector z, IntegerVector nb,
                                NumericVector w, IntegerVector nnb, int kmax,
                                int nperm, int threads = 1) {
  const int n = z.size();
  NumericVector p(n);
  std::vector<unsigned int> seeds(n);
  for (int i = 0; i < n; ++i) {
    seeds[i] = static_cast<unsigned int>(R::unif_rand() * 4294967295.0);
  }
  const double *Z = z.begin(), *W = w.begin();
  const int *NB = nb.begin(), *NN = nnb.begin();
  double *P = p.begin();
#ifdef _OPENMP
#pragma omp parallel for num_threads(tmr_threads(threads)) schedule(dynamic, 16)
#endif
  for (int i = 0; i < n; ++i) {
    const int k = NN[i];
    double obs = 0.0;
    for (int r = 0; r < k; ++r) obs += W[i * kmax + r] * Z[NB[i * kmax + r] - 1];
    std::vector<int> pool;
    pool.reserve(n - 1);
    for (int j = 0; j < n; ++j) if (j != i) pool.push_back(j);
    std::mt19937 gen(seeds[i]);
    int ge = 0, le = 0;
    const int m = n - 1;
    for (int b = 0; b < nperm; ++b) {
      double sim = 0.0;
      for (int r = 0; r < k; ++r) {
        std::uniform_int_distribution<int> pick(r, m - 1);
        const int q = pick(gen);
        std::swap(pool[r], pool[q]);
        sim += W[i * kmax + r] * Z[pool[r]];
      }
      if (sim >= obs) ++ge;
      if (sim <= obs) ++le;
    }
    P[i] = std::min(1.0, (1.0 + std::min(ge, le)) * 2.0 / (nperm + 1.0));
  }
  return p;
}

// Longest edge of the minimum spanning tree of a distance matrix (Prim's
// algorithm, O(n^2)): the truncation distance used by geo_mem().
// [[Rcpp::export]]
double geo_mst_max_edge_cpp(NumericMatrix d) {
  const int n = d.nrow();
  if (n < 2) return 0.0;
  std::vector<double> best(n, std::numeric_limits<double>::infinity());
  std::vector<bool> in(n, false);
  in[0] = true;
  for (int j = 1; j < n; ++j) if (std::isfinite(d(0, j))) best[j] = d(0, j);
  double max_edge = 0.0;
  for (int step = 1; step < n; ++step) {
    int pick = -1;
    double val = std::numeric_limits<double>::infinity();
    for (int j = 0; j < n; ++j) {
      if (!in[j] && best[j] < val) { val = best[j]; pick = j; }
    }
    if (pick < 0) break;  // disconnected (infinite distances)
    in[pick] = true;
    if (val > max_edge) max_edge = val;
    for (int j = 0; j < n; ++j) {
      const double dj = d(pick, j);
      if (!in[j] && std::isfinite(dj) && dj < best[j]) best[j] = dj;
    }
  }
  return max_edge;
}

// Hill numbers of class abundances in a square moving window. `cls` holds
// class ids 1..k (NA_INTEGER = no data), row-major nrow x ncol. For each
// cell, the classes in the (2h+1) x (2h+1) window are counted and Hill
// numbers of order q are computed (q = 1 as the limit, exp(Shannon)).
// Windows with fewer than `min_cells` valid cells give NA.
// [[Rcpp::export]]
NumericMatrix geo_window_hill_cpp(IntegerVector cls, int nrow, int ncol, int h,
                                  int k, NumericVector q, int min_cells,
                                  int threads = 1) {
  const int n = nrow * ncol, nq = q.size();
  NumericMatrix out(n, nq);
  const int *C = cls.begin();
  const double *Q = q.begin();
#ifdef _OPENMP
#pragma omp parallel for num_threads(tmr_threads(threads)) schedule(dynamic, 32)
#endif
  for (int r = 0; r < nrow; ++r) {
    std::vector<int> cnt(k + 1, 0);
    for (int c = 0; c < ncol; ++c) {
      const int i = r * ncol + c;
      if (C[i] == NA_INTEGER) {
        for (int j = 0; j < nq; ++j) out(i, j) = NA_REAL;
        continue;
      }
      std::fill(cnt.begin(), cnt.end(), 0);
      int tot = 0;
      for (int rr = std::max(0, r - h); rr <= std::min(nrow - 1, r + h); ++rr) {
        for (int cc = std::max(0, c - h); cc <= std::min(ncol - 1, c + h); ++cc) {
          const int v = C[rr * ncol + cc];
          if (v == NA_INTEGER || v < 1 || v > k) continue;
          ++cnt[v];
          ++tot;
        }
      }
      if (tot < min_cells) {
        for (int j = 0; j < nq; ++j) out(i, j) = NA_REAL;
        continue;
      }
      for (int j = 0; j < nq; ++j) {
        const double qq = Q[j];
        double d;
        if (std::fabs(qq - 1.0) < 1e-12) {
          double hsh = 0.0;
          for (int s = 1; s <= k; ++s) if (cnt[s] > 0) {
            const double p = static_cast<double>(cnt[s]) / tot;
            hsh -= p * std::log(p);
          }
          d = std::exp(hsh);
        } else if (std::fabs(qq) < 1e-12) {
          int rich = 0;
          for (int s = 1; s <= k; ++s) if (cnt[s] > 0) ++rich;
          d = rich;
        } else {
          double sm = 0.0;
          for (int s = 1; s <= k; ++s) if (cnt[s] > 0) {
            sm += std::pow(static_cast<double>(cnt[s]) / tot, qq);
          }
          d = std::pow(sm, 1.0 / (1.0 - qq));
        }
        out(i, j) = d;
      }
    }
  }
  return out;
}
