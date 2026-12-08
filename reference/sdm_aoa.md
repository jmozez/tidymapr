# Where can a model be trusted? Area of applicability and MESS

Models fitted to environmental predictors, such as species distribution
models ([`sdm_fit()`](https://tidymapr.in4metrix.dev/reference/sdm.md)),
are unreliable where new locations have predictor values unlike any in
the training data.

`sdm_aoa()` computes the dissimilarity index (DI) and the area of
applicability (AOA) of Meyer and Pebesma (2021), as in the CAST package:
predictors are standardised by the training data and optionally weighted
by their importance; DI is the distance from each new location to its
nearest training point, divided by the mean distance between training
points. The threshold is the upper whisker (third quartile plus 1.5
times the interquartile range) of the DI of the training points, each
measured to the nearest training point outside its own cross-validation
fold (or to the nearest other point without folds), capped at the
largest training DI. Locations with DI above the threshold are outside
the AOA.

`sdm_mess()` computes the multivariate environmental similarity surface
(MESS) of Elith et al. (2010), as in `dismo::mess()` and
[`predicts::mess()`](https://rdrr.io/pkg/predicts/man/mess.html):
negative values show extrapolation beyond the training range of at least
one predictor, and `mod` names the most dissimilar predictor.

## Usage

``` r
sdm_aoa(train, newdata, predictors = NULL, weights = NULL, folds = NULL)

sdm_mess(train, newdata, predictors = NULL)
```

## Arguments

- train:

  A data frame of training data with the predictor columns, or a
  `tmr_sdm` from
  [`sdm_fit()`](https://tidymapr.in4metrix.dev/reference/sdm.md) (its
  training data are used).

- newdata:

  A data frame of new locations with the same predictors.

- predictors:

  Character vector of predictor columns. Defaults to the predictors of a
  `tmr_sdm`, else is required.

- weights:

  Optional named numeric vector of predictor importance (such as
  absolute standardised coefficients); all 1 when `NULL`.

- folds:

  Optional vector of cross-validation fold labels for the rows of
  `train`, such as spatial blocks, so the threshold reflects the
  cross-validation used to assess the model.

## Value

`sdm_aoa()` returns `newdata` as a tibble with `di` and `aoa` (`TRUE`
inside the area of applicability), and the threshold in the attribute
`"threshold"`. `sdm_mess()` returns `newdata` with `mess` and `mod`.

## References

Meyer, H. and Pebesma, E. (2021). Predicting into unknown space?
Estimating the area of applicability of spatial prediction models.
Methods in Ecology and Evolution, 12, 1620-1633.
[doi:10.1111/2041-210X.13650](https://doi.org/10.1111/2041-210X.13650)

Elith, J., Kearney, M. and Phillips, S. (2010). The art of modelling
range-shifting species. Methods in Ecology and Evolution, 1, 330-342.
[doi:10.1111/j.2041-210X.2010.00036.x](https://doi.org/10.1111/j.2041-210X.2010.00036.x)

## Examples

``` r
set.seed(1)
train <- data.frame(temp = runif(60, 18, 24), rain = runif(60, 2000, 3000))
new <- data.frame(
  temp = c(20, 23, 28, 15),
  rain = c(2500, 2900, 2500, 4000)
)
sdm_aoa(train, new, predictors = c("temp", "rain"))
#> # A tibble: 4 × 4
#>    temp  rain    di aoa  
#>   <dbl> <dbl> <dbl> <lgl>
#> 1    20  2500 0.227 TRUE 
#> 2    23  2900 0.167 TRUE 
#> 3    28  2500 1.40  FALSE
#> 4    15  4000 2.53  FALSE
sdm_mess(train, new, predictors = c("temp", "rain"))
#> # A tibble: 4 × 4
#>    temp  rain   mess mod  
#>   <dbl> <dbl>  <dbl> <chr>
#> 1    20  2500   53.3 temp 
#> 2    23  2900   16.7 rain 
#> 3    28  2500  -69.0 temp 
#> 4    15  4000 -103.  rain 
```
