test_that("tmr_local_seed() makes draws reproducible and restores the stream", {
  f <- function(seed) {
    tmr_local_seed(seed)
    stats::runif(3)
  }
  expect_identical(f(42), f(42))

  set.seed(7)
  expected <- stats::runif(2)
  set.seed(7)
  f(42)
  expect_identical(stats::runif(2), expected)
})

test_that("tmr_local_seed(NULL) leaves the random stream alone", {
  f <- function() {
    tmr_local_seed(NULL)
    stats::runif(1)
  }
  set.seed(3)
  a <- c(f(), stats::runif(1))
  set.seed(3)
  b <- stats::runif(2)
  expect_identical(a, b)
})

test_that("geo_moran(seed = ) does not reset the user's random numbers", {
  g <- expand.grid(x = 1:5, y = 1:5)
  g$val <- g$x + g$y
  set.seed(11)
  expected <- stats::runif(2)
  set.seed(11)
  r1 <- geo_moran(g, val, lon = x, lat = y, nperm = 49, seed = 1)
  expect_identical(stats::runif(2), expected)
  r2 <- geo_moran(g, val, lon = x, lat = y, nperm = 49, seed = 1)
  expect_identical(r1$p.value, r2$p.value)
})
