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
