test_that("geo_conformal() intervals reach their nominal coverage", {
  skip_if_not_installed("sf")
  set.seed(3)
  f <- function(x, y) sin(x / 15) + cos(y / 20)
  cov <- vapply(1:5, function(r) {
    x <- runif(200, 0, 100)
    y <- runif(200, 0, 100)
    pts <- sf::st_as_sf(data.frame(x, y, z = f(x, y) + rnorm(200, 0, 0.3)),
      coords = c("x", "y"), crs = 32633
    )
    tx <- runif(300, 0, 100)
    ty <- runif(300, 0, 100)
    test <- sf::st_as_sf(data.frame(x = tx, y = ty), coords = c("x", "y"), crs = 32633)
    truth <- f(tx, ty) + rnorm(300, 0, 0.3)
    out <- geo_conformal(pts, z, test, method = "idw", folds = 10, level = 0.9)
    mean(truth >= out$conf.low & truth <= out$conf.high)
  }, numeric(1))
  expect_gt(mean(cov), 0.85)
  expect_lt(mean(cov), 0.96)
})

test_that("geo_conformal() returns the grid with intervals and checks input", {
  skip_if_not_installed("sf")
  set.seed(1)
  pts <- sf::st_as_sf(data.frame(x = runif(60, 0, 10), y = runif(60, 0, 10)),
    coords = c("x", "y"), crs = 32633
  )
  pts$z <- rnorm(60)
  grid <- sf::st_as_sf(expand.grid(x = 1:3, y = 1:3), coords = c("x", "y"), crs = 32633)
  out <- geo_conformal(pts, z, grid, folds = 5, seed = 1)
  expect_true(all(c("prediction", "conf.low", "conf.high") %in% names(out)))
  expect_true(all(out$conf.low <= out$prediction & out$prediction <= out$conf.high))
  sp <- geo_conformal(pts, z, grid, folds = 5, blocks = "spatial", seed = 1)
  expect_equal(nrow(sp), 9)
  expect_error(geo_conformal(pts, z, grid, level = 2), "between 0 and 1")
  expect_error(geo_conformal(pts, z, grid, folds = 1), "folds")
  expect_error(geo_conformal(as.data.frame(pts), z, grid), "sf")
})
