# Neural Network training — Task 15

## Gradient Descent

For each parameter theta, theta_new = theta_old - learningRate * gradient. The gradient is for full MSE, including the factor of two. Compute all four arrays W1,b1,W2,b2 from the unchanged model, then commit via setParameters. Reject invalid dimensions, nonfinite gradients, nonpositive/nonfinite learning rate and overflow; failed updates leave the original arrays intact. Example from Task 14: W1=[[1,2],[-1,1],[1,-1]], b1=(1,0,-3), W2=[[-2,4,3]], b2=-1; gradient dW1=[[32,-16],[0,0],[0,0]], db1=(16,0,0), dW2=[[-8,0,0]], db2=-8. Rate 0.125 gives W1=[[-3,4],[-1,1],[1,-1]], b1=(-1,0,-3), W2=[[-1,4,3]], b2=0.

## Training and inference

NeuralRegressor owns its NeuralNetwork and training-only Standardizer. Fit accepts raw training rows, checks dimensions, fits a local scaler once, standardizes X/y and initializes a fresh local network using its config seed. Each epoch traverses all samples exactly once, optionally shuffling indices with mt19937 and a separate configurable shuffle seed. Each batch computes a mean gradient with current weights, then updates once. A final partial batch uses its actual count. Batch size >= n is full batch; 1 is stochastic gradient descent. Default options: rate 0.02, 600 epochs, batch 64, shuffle enabled, shuffle seed 42; architecture and initialization seed are set in NeuralConfig. These are preliminary engineering choices, not tuned traffic hyperparameters. Same config/data/options reproducible in the tested build environment; cross-standard-library bitwise equality not promised.

An epoch is one full pass over the training rows. A batch is a group of rows used to compute one mean gradient. Updates = epochs * ceil(n/batchSize) on successful completion. History index 0 is initial standardized MSE; each subsequent value is evaluated on all training rows using the same post-epoch parameters. No monotonic decrease guarantee. Fixed epoch budget is termination, not evidence of convergence. No early stopping or validation yet.

A successful fit publishes the local network and scaler together. Prediction uses the stored scaler and inverse target transform, with no fitting or clipping. Initial or failed-first-fit inference throws. Invalid fit arguments throw; arithmetic overflow returns success=false, termination=numerical_failure, message, and progress counters (updates may include a partial epoch; history/finalMse refer to the last fully evaluated state, NaN if no initial evaluation succeeded). Previous successful fit remains usable after any failed refit. No partial model is published. Repeated successful fits restart from initialization, not warm-start.

## Synthetic experiments

Fixed seed 42 for initialization and shuffling, 1–8–1 network, 41 training points x=-2,-1.9,...,2, rate .02, 600 epochs, batch 16 (16+16+9, 1800 updates), shuffle on. Targets y=3x+2, y=2|x|+1, y=7. Same options for all, no seed search. Predeclared standardized MSE thresholds .02/.03/.005 respectively. Log initial/final MSE, raw training MAE/RMSE and epochs 0,1,10,100,300,600. These are synthetic in-sample learning checks, not held-out accuracy or METR-LA results. Actual execution evidence follows after CI.

## Complexity and limits

For n rows, d features, h hidden units, E epochs and batch size B, time O(E*n*(hd+h)) including a full post-epoch evaluation. Working storage O(nd+n+Bd+hd+h+E) including standardized data, shuffled indices, copied batch, local model and loss history (excluding caller input). Parameter update O(hd+h) time and temporary space. No hardware benchmark, adaptive optimizer, validation-based selection or neural routing integration. The training API cannot infer whether the caller supplied only training rows; future chronological pipeline enforces that. Physical topology and Windows/cross-library verification remain outstanding.

Build CMake and run ctest --test-dir build --output-on-failure. build/test_neural_training prints synthetic history. Full workflow regenerates the original 119-day baseline reports and routing diagnostics; no neural traffic training yet.

## Executed verification

Implementation c799293b7254e84c3db9c095a1157da8cbba93f6, test-only fixes c33a6118f647357cc669b709327251de04502053 and fdc59dcb015c2843e9c719070c61a5c5b4c6369d. The first two attempts failed two exact-equality mean assertions (rounding near 0 and 1); the training algorithm, seeds, loss thresholds and data were unchanged. See initial full run 46935683148 and intermediate regression run 46935743052. Corrected Linux [regression 46935919666](https://github.com/jawad-48/SPL1/actions/runs/46935919666) and [full experiment 46935919715](https://github.com/jawad-48/SPL1/actions/runs/46935919715) both passed all 18 CTest suites. New training checks 54/54, previous math/initialization/forward/backpropagation checks 46/31/49/42 all passed, all 143 finite differences retained. No compiler warning or error lines observed. Full 15/30-minute reports matched reference text exactly and full routing diagnostic matched Task 14 (10280 origins, 308400 independent comparisons; demo ETA 3.474 min, direct second-best waypoint sequence).

Actual synthetic results and selected epoch history (standardized MSE; raw error metrics in synthetic target units):

```text
SYNTHETIC linear n=41 epochs=600 updates=1800 rate=2.000000000000e-02 batch=16 seed=42 shuffle_seed=42 initial=3.600955818405e+00 final=2.674313038145e-06 raw_mae=2.737916886827e-03 raw_rmse=5.804855233392e-03
HISTORY linear 0=3.600955818405e+00 1=1.625967377999e+00 10=4.617804304057e-02 100=9.323379316665e-04 300=6.900975200281e-06 600=2.674313038145e-06
SYNTHETIC piecewise n=41 epochs=600 updates=1800 rate=2.000000000000e-02 batch=16 seed=42 shuffle_seed=42 initial=3.831151383948e+00 final=3.366108156829e-04 raw_mae=6.386220213690e-03 raw_rmse=2.172777412402e-02
HISTORY piecewise 0=3.831151383948e+00 1=2.121181762438e+00 10=7.050841491126e-01 100=9.298008673338e-03 300=9.136537479442e-04 600=3.366108156829e-04
SYNTHETIC constant n=41 epochs=600 updates=1800 rate=2.000000000000e-02 batch=16 seed=42 shuffle_seed=42 initial=1.641860117610e+00 final=5.991399641698e-09 raw_mae=5.926866717752e-05 raw_rmse=7.740413194204e-05
HISTORY constant 0=1.641860117610e+00 1=6.276781493963e-01 10=2.534537804429e-02 100=5.297380432437e-04 300=5.515822443055e-06 600=5.991399641698e-09
```

All three predeclared thresholds passed. Termination was the fixed epoch budget, not a validation-selected convergence claim. No held-out or METR-LA neural accuracy experiment conducted.
