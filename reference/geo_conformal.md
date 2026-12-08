# Conformal prediction intervals for spatial interpolation

Wraps
[`geo_interpolate()`](https://tidymapr.in4metrix.dev/reference/geo_interpolate.md)
in CV+ conformal prediction (Barber et al. 2021): the data are split
into folds, the surface is refitted without each fold, and the
out-of-fold errors set the width of a prediction interval at every
target. The intervals need no assumption about the variogram or the
error distribution: they are calibrated by the model's own
cross-validated errors, so a poor model gets wide intervals. Kriging
variances, by contrast, are only right when the variogram is.

## Usage

``` r
geo_conformal(
  data,
  value,
  grid,
  ...,
  folds = 10,
  level = 0.9,
  blocks = c("random", "spatial"),
  seed = NULL
)
```

## Arguments

- data:

  An `sf` point table.

- value:

  \<[`data-masking`](https://dplyr.tidyverse.org/reference/dplyr_data_masking.html)\>
  Numeric column to interpolate.

- grid:

  Where to predict: a
  [`terra::SpatRaster`](https://rspatial.github.io/terra/reference/SpatRaster-class.html)
  template (every cell centre is predicted) or an `sf` point table.

- ...:

  Arguments passed to
  [`geo_interpolate()`](https://tidymapr.in4metrix.dev/reference/geo_interpolate.md)
  (for example `method`, `power`, `model`, `psill`, `range`).

- folds:

  Number of folds.

- level:

  Nominal coverage of the prediction intervals.

- blocks:

  `"random"` folds or `"spatial"` blocks (k-means on the coordinates);
  see Details.

- seed:

  Optional seed for the folds.

## Value

`grid` (an `sf` point table) with the prediction from all the data and
the columns `conf.low` and `conf.high`.

## Details

CV+ guarantees coverage of at least `1 - 2 * (1 - level)` for
exchangeable data and is usually close to `level` in practice. Choose
the folds for the targets:

- `blocks = "random"` (default) for targets among the samples
  (interpolation). In simulations of a smooth surface sampled at random,
  90% intervals covered 90.4% (IDW) and 90.5% (kriging) of new
  observations.

- `blocks = "spatial"` (k-means blocks; Roberts et al. 2017) for targets
  away from the samples (extrapolation, gaps in sampling). Held-out
  blocks mimic that distance, so the intervals are wider; for targets
  among the samples they over-cover (98-99% for a nominal 90%).

## References

Barber, R. F., Candes, E. J., Ramdas, A. and Tibshirani, R. J. (2021).
Predictive inference with the jackknife+. *Annals of Statistics*, 49(1),
486-507. [doi:10.1214/20-AOS1965](https://doi.org/10.1214/20-AOS1965)

Roberts, D. R. et al. (2017). Cross-validation strategies for data with
temporal, spatial, hierarchical, or phylogenetic structure. *Ecography*,
40(8), 913-929.
[doi:10.1111/ecog.02881](https://doi.org/10.1111/ecog.02881)

## Examples

``` r
set.seed(1)
pts <- sf::st_as_sf(
  data.frame(x = runif(150, 0, 100), y = runif(150, 0, 100)),
  coords = c("x", "y"), crs = 32633
)
xy <- sf::st_coordinates(pts)
pts$z <- sin(xy[, 1] / 15) + cos(xy[, 2] / 20) + rnorm(150, 0, 0.2)
grid <- sf::st_as_sf(expand.grid(x = seq(5, 95, 10), y = seq(5, 95, 10)),
  coords = c("x", "y"), crs = 32633)
out <- geo_conformal(pts, z, grid, method = "idw", folds = 8, seed = 1)
head(out)
#> Simple feature collection with 6 features and 3 fields
#> Geometry type: POINT
#> Dimension:     XY
#> Bounding box:  xmin: 5 ymin: 5 xmax: 55 ymax: 5
#> Projected CRS: WGS 84 / UTM zone 33N
#>       geometry prediction   conf.low conf.high
#> 1  POINT (5 5)  1.0305459  0.3260116 1.7290324
#> 2 POINT (15 5)  1.2567480  0.5637379 1.9344281
#> 3 POINT (25 5)  1.0774093  0.3960008 1.7496910
#> 4 POINT (35 5)  0.8179294  0.1218942 1.4750313
#> 5 POINT (45 5)  0.4697540 -0.2420614 1.1237943
#> 6 POINT (55 5)  0.2297446 -0.4816371 0.8875613
```
