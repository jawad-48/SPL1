# Neural Network backpropagation — Task 14

## Objective and scope

The existing 6–8–1 network gains full squared error and analytical gradients, without any parameter updates or training. Inputs and targets are already standardized; callers will fit the shared Standardizer on training data only in the training phase. Dataset loading, routing, and Linear Regression are unchanged.

For a scalar output p and target y, L=(p-y)^2. For n samples MSE=(1/n) sum L_i. The output derivative is delta2=2(p-y). Linear Regression uses half-MSE for optimization, so its derivative lacks this factor of two; do not mix the conventions. ReLU'(z)=1 for z>0 and 0 for z<0. At zero the left and right slopes differ, so no ordinary derivative exists; choose subgradient zero.

## Chain rule and dimensions

For d inputs and h hidden units, forward computes z1=W1*x+b1, a1=ReLU(z1), p=W2*a1+b2. Then:

- dW2 = delta2 * a1^T (1 by h), db2 = [delta2] (length 1).
- delta1[j] = W2[0][j] * delta2 * ReLU'(z1[j]) (length h).
- dW1 = delta1 * x^T (h by d), db1 = delta1 (length h).

The chain rule multiplies derivatives along the computational path. A zero ReLU derivative contributes zero, so skip its multiplication (also avoids irrelevant overflow). The shared outerProduct helper implements the weight gradients. lossAndGradients computes a fresh forward pass internally to avoid stale activations. Both APIs are const; neither changes model state. batchLossAndGradients averages loss and every gradient over n samples with divide-before-accumulate arithmetic; it holds no per-batch activation cache.

## Hand-worked example

Use the Task 13 synthetic 2–3–1 network W1=[[1,2],[-1,1],[1,-1]], b1=(1,0,-3), W2=[[-2,4,3]], b2=-1. x=(2,-1), target=1. z1=(1,-3,0), a1=(1,0,0), prediction=-3. Error=-4, loss=16, delta2=-8. dW2=[[-8,0,0]], db2=(-8). Hidden delta=(16,0,0), so dW1=[[32,-16],[0,0],[0,0]], db1=(16,0,0). For second sample x=(0,-1), target=1, all hidden activations are zero, p=-1, L=4, db2=-4, other gradients zero. Batch averages: loss=10, dW1=[[16,-8],[0,0],[0,0]], db1=(8,0,0), dW2=[[-4,0,0]], db2=(-6).

## Numerical verification

Central differences approximate each partial derivative with [L(theta+eps)-L(theta-eps)]/(2*eps). Tests use an independent direct-loop loss implementation (not production forward, loss or gradients), epsilon=1e-6, absolute tolerance=1e-6, and check the preactivations are farther from zero than ten times the largest possible perturbation in hidden sums. The hand-worked example tests the zero subgradient directly; its third bias is shifted to -2.5 only for the smooth numerical check. Compare all 13 parameters in a 2–3–1 model, all 65 in the initialized 6–8–1 single-sample model, and all 65 for a three-sample batch. Actual results are recorded after CI.

Invalid and empty arrays, inconsistent shapes, nonfinite values, and nonfinite intermediate loss or gradients are rejected. Extreme finite values can exceed double arithmetic; no arbitrary precision or compensated accumulation is claimed. Finite differences only verify these tested cases, not every possible parameter vector. Time O(hd+h) per sample, O(n(hd+h)) per batch; extra working/output space O(hd+h), independent of n excluding input data. No benchmark or neural traffic accuracy is claimed. Windows and physical road geometry remain unverified.

Run cmake build and ctest --test-dir build --output-on-failure; build/test_neural_backpropagation prints gradient-check statistics. The full experiment additionally regenerates both 119-day baseline reports and runs routing diagnostics. Training starts in Task 15.
