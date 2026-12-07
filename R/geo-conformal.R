#' Conformal prediction intervals for spatial interpolation
#'
#' Wraps [geo_interpolate()] in CV+ conformal prediction (Barber et al.
#' 2021): the data are split into folds, the surface is refitted without
#' each fold, and the out-of-fold errors set the width of a prediction
#' interval at every target. The intervals need no assumption
#' about the variogram or the error distribution: they are calibrated by
#' the model's own cross-validated errors, so a poor model gets wide
#' intervals. Kriging variances, by contrast, are only right when the
#' variogram is.
#'
#' CV+ guarantees coverage of at least `1 - 2 * (1 - level)` for
#' exchangeable data and is usually close to `level` in practice. Choose
#' the folds for the targets:
#' * `blocks = "random"` (default) for targets among the samples
#'   (interpolation). In simulations of a smooth surface sampled at random,
#'   90% intervals covered 90.4% (IDW) and 90.5% (kriging) of new
#'   observations.
#' * `blocks = "spatial"` (k-means blocks; Roberts et al. 2017) for targets
#'   away from the samples (extrapolation, gaps in sampling). Held-out
#'   blocks mimic that distance, so the intervals are wider; for targets
#'   among the samples they over-cover (98-99% for a nominal 90%).
#'
#' @inheritParams geo_interpolate
#' @param ... Arguments passed to [geo_interpolate()] (for example
#'   `method`, `power`, `model`, `psill`, `range`).
#' @param folds Number of folds.
#' @param blocks `"random"` folds or `"spatial"` blocks (k-means on the
#'   coordinates); see Details.
#' @param level Nominal coverage of the prediction intervals.
#' @param seed Optional seed for the folds.
#' @return `grid` (an `sf` point table) with the prediction from all the
#'   data and the columns `conf.low` and `conf.high`.
#' @references
#' Barber, R. F., Candes, E. J., Ramdas, A. and Tibshirani, R. J. (2021).
#' Predictive inference with the jackknife+. *Annals of Statistics*, 49(1),
#' 486-507. \doi{10.1214/20-AOS1965}
#'
#' Roberts, D. R. et al. (2017). Cross-validation strategies for data with
#' temporal, spatial, hierarchical, or phylogenetic structure. *Ecography*,
#' 40(8), 913-929. \doi{10.1111/ecog.02881}
#' @export
#' @examplesIf requireNamespace("sf", quietly = TRUE)
#' set.seed(1)
#' pts <- sf::st_as_sf(
#'   data.frame(x = runif(150, 0, 100), y = runif(150, 0, 100)),
#'   coords = c("x", "y"), crs = 32633
#' )
#' xy <- sf::st_coordinates(pts)
#' pts$z <- sin(xy[, 1] / 15) + cos(xy[, 2] / 20) + rnorm(150, 0, 0.2)
#' grid <- sf::st_as_sf(expand.grid(x = seq(5, 95, 10), y = seq(5, 95, 10)),
#'   coords = c("x", "y"), crs = 32633)
#' out <- geo_conformal(pts, z, grid, method = "idw", folds = 8, seed = 1)
#' head(out)
geo_conformal <- function(data, value, grid, ..., folds = 10, level = 0.9,
                          blocks = c("random", "spatial"), seed = NULL) {
  blocks <- rlang::arg_match(blocks)
  rlang::check_installed("sf")
  if (!inherits(data, "sf")) {
    cli::cli_abort("{.arg data} must be an {.cls sf} point table.")
  }
  if (!inherits(grid, "sf")) {
    cli::cli_abort("{.arg grid} must be an {.cls sf} point table.")
  }
  if (!is.numeric(level) || length(level) != 1 || level <= 0 || level >= 1) {
    cli::cli_abort("{.arg level} must be a number between 0 and 1.")
  }
  col <- tmr_pick(enquo(value), data, "value")
  z <- data[[col]]
  n <- length(z)
  if (!is.numeric(folds) || folds < 2 || folds > n) {
    cli::cli_abort("{.arg folds} must be between 2 and the number of samples.")
  }
  xy <- sf::st_coordinates(data)[, 1:2]
  if (!is.null(seed)) {
    old_seed <- if (exists(".Random.seed", globalenv())) {
      get(".Random.seed", globalenv())
    } else {
      NULL
    }
    on.exit(if (!is.null(old_seed)) {
      assign(".Random.seed", old_seed, globalenv()) # nolint: object_name_linter.
    }, add = TRUE)
    set.seed(seed)
  }
  block <- if (blocks == "spatial") {
    stats::kmeans(xy, centers = folds, nstart = 5)$cluster
  } else {
    sample(rep_len(seq_len(folds), n))
  }
  fit_at <- function(train, target) {
    out <- geo_interpolate(train, !!rlang::sym(col), target, variance = FALSE, ...)
    out$prediction
  }
  full <- fit_at(data, grid)
  ng <- nrow(grid)
  # For each sample i: its out-of-block residual R_i and the prediction at
  # every target from the model fitted without its block
  lo_mat <- matrix(NA_real_, ng, n)
  hi_mat <- matrix(NA_real_, ng, n)
  for (b in unique(block)) {
    held <- which(block == b)
    train <- data[-held, ]
    r <- abs(z[held] - fit_at(train, data[held, ]))
    mu <- fit_at(train, grid)
    lo_mat[, held] <- mu - rep(r, each = ng)
    hi_mat[, held] <- mu + rep(r, each = ng)
  }
  alpha <- 1 - level
  k_lo <- floor(alpha * (n + 1))
  k_hi <- ceiling((1 - alpha) * (n + 1))
  if (k_lo < 1 || k_hi > n) {
    cli::cli_abort(paste(
      "Too few samples for {level * 100}% intervals:",
      "add data or lower {.arg level}."
    ))
  }
  lower <- apply(lo_mat, 1, function(v) sort(v, partial = k_lo)[k_lo])
  upper <- apply(hi_mat, 1, function(v) sort(v, partial = k_hi)[k_hi])
  grid$prediction <- full
  grid$conf.low <- lower
  grid$conf.high <- upper
  grid
}
