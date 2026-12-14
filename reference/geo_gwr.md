# Geographically weighted regression

Fits a linear regression separately at each location, weighting the
other observations by their distance (Fotheringham et al. 2002), so the
coefficients can vary in space. The bandwidth (a distance, or a number
of nearest neighbours when `adaptive = TRUE`) is chosen by minimising
the corrected Akaike information criterion (AICc) or the leave-one-out
cross-validation score, with a golden-section search, as in the GWmodel
package (Gollini et al. 2015). Distances are great-circle kilometres on
longitude and latitude, or Euclidean on projected coordinates with
`lonlat = FALSE`.

Map the local coefficients with
[`geo_map()`](https://tidymapr.in4metrix.dev/reference/geo-map.md) or
[`plot_bubble()`](https://tidymapr.in4metrix.dev/reference/thematic-maps.md).
A coefficient that varies little across space suggests the global model
is adequate; compare `aicc` with that of
[`stats::lm()`](https://rdrr.io/r/stats/lm.html) (`aicc_global`).

## Usage

``` r
geo_gwr(
  data,
  formula,
  lon = lon,
  lat = lat,
  bandwidth = NULL,
  kernel = c("bisquare", "gaussian"),
  adaptive = TRUE,
  criterion = c("aicc", "cv"),
  lonlat = TRUE
)
```

## Arguments

- data:

  A data frame with one row per location.

- formula:

  A model formula, such as `y ~ x1 + x2`.

- lon, lat:

  Coordinate columns.

- bandwidth:

  Bandwidth: a number of neighbours when `adaptive = TRUE`, else a
  distance (kilometres for longitude and latitude). `NULL` (default)
  selects it.

- kernel:

  `"bisquare"` (default) or `"gaussian"`.

- adaptive:

  Use an adaptive bandwidth (a fixed number of nearest neighbours)?

- criterion:

  Bandwidth selection criterion: `"aicc"` or `"cv"`.

- lonlat:

  Are the coordinates longitude and latitude in degrees?

## Value

A `tmr_gwr` tibble: `data` with, for each term, the local coefficient
(named after the term, with `(Intercept)` as `intercept`), its standard
error (`se_<term>`) and t value (`t_<term>`), plus `.fitted`, `.resid`
and `.local_r2` (the geographically weighted R-squared around the
weighted local mean). The attribute `"gwr"` holds `bandwidth`, `kernel`,
`adaptive`, `aicc`, `aicc_global`, `r_squared`, `enp` (effective number
of parameters, 2 tr(S) - tr(S'S), as reported by GWmodel) and `sigma`;
[`print()`](https://rdrr.io/r/base/print.html) shows them.

## References

Fotheringham, A. S., Brunsdon, C. and Charlton, M. (2002).
Geographically Weighted Regression: The Analysis of Spatially Varying
Relationships. Wiley, Chichester. ISBN 978-0-471-49616-8.

Gollini, I., Lu, B., Charlton, M., Brunsdon, C. and Harris, P. (2015).
GWmodel: an R package for exploring spatial heterogeneity using
geographically weighted models. Journal of Statistical Software, 63(17),
1-50. [doi:10.18637/jss.v063.i17](https://doi.org/10.18637/jss.v063.i17)

## Examples

``` r
# Boston housing, corrected coordinates (Gilley and Pace 1996)
boston <- spData::boston.c
fit <- geo_gwr(boston, log(CMEDV) ~ RM + LSTAT, lon = LON, lat = LAT)
fit
#> Geographically weighted regression (bisquare kernel), bandwidth 29 nearest
#> neighbours (by AICc).
#> AICc -411.72 (global model -47.17); R-squared 0.918; effective parameters
#> 157.8; n = 506.
#> # A tibble: 506 × 30
#>    TOWN     TOWNNO TRACT   LON   LAT  MEDV CMEDV    CRIM    ZN INDUS CHAS    NOX
#>    <fct>     <int> <int> <dbl> <dbl> <dbl> <dbl>   <dbl> <dbl> <dbl> <fct> <dbl>
#>  1 Nahant        0  2011 -71.0  42.3  24    24   0.00632  18    2.31 0     0.538
#>  2 Swampsc…      1  2021 -71.0  42.3  21.6  21.6 0.0273    0    7.07 0     0.469
#>  3 Swampsc…      1  2022 -70.9  42.3  34.7  34.7 0.0273    0    7.07 0     0.469
#>  4 Marbleh…      2  2031 -70.9  42.3  33.4  33.4 0.0324    0    2.18 0     0.458
#>  5 Marbleh…      2  2032 -70.9  42.3  36.2  36.2 0.0690    0    2.18 0     0.458
#>  6 Marbleh…      2  2033 -70.9  42.3  28.7  28.7 0.0298    0    2.18 0     0.458
#>  7 Salem         3  2041 -70.9  42.3  22.9  22.9 0.0883   12.5  7.87 0     0.524
#>  8 Salem         3  2042 -70.9  42.3  27.1  22.1 0.145    12.5  7.87 0     0.524
#>  9 Salem         3  2043 -70.9  42.3  16.5  16.5 0.211    12.5  7.87 0     0.524
#> 10 Salem         3  2044 -70.9  42.3  18.9  18.9 0.170    12.5  7.87 0     0.524
#> # ℹ 496 more rows
#> # ℹ 18 more variables: RM <dbl>, AGE <dbl>, DIS <dbl>, RAD <int>, TAX <int>,
#> #   PTRATIO <dbl>, B <dbl>, LSTAT <dbl>, intercept <dbl>, se_intercept <dbl>,
#> #   t_intercept <dbl>, se_RM <dbl>, t_RM <dbl>, se_LSTAT <dbl>, t_LSTAT <dbl>,
#> #   .fitted <dbl>, .resid <dbl>, .local_r2 <dbl>
summary(fit$LSTAT)
#>     Min.  1st Qu.   Median     Mean  3rd Qu.     Max. 
#> -0.07708 -0.03592 -0.02518 -0.02526 -0.01383  0.01118 
```
