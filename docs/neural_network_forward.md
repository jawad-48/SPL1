# Neural forward propagation — Task 13

## Scope

The neural module now computes a forward pass using its current parameters; it is not trained. Production routing continues to use the existing Linear Regression model. No loss, gradient, training, or neural traffic accuracy is implemented or claimed.

## Mathematics and shape

For d inputs and h hidden neurons, x is a length-d standardized feature vector. W1 is h by d, b1 is length h; z1 = W1*x+b1 is length h. ReLU(z) = max(0,z) element by element gives a1, length h. W2 is 1 by h, b2 is length 1, and prediction = (W2*a1+b2)[0] is a scalar in standardized target units. Output is linear, including negative standardized predictions. ReLU provides nonlinearity so the two affine layers do not simply collapse into one affine function.

### Worked 2–3–1 example

x=(2,-1), W1=[[1,2],[-1,1],[1,-1]], b1=(1,0,-3).
z1=(2-2+1,-2-1,2+1-3)=(1,-3,0).
a1=(1,0,0). W2=[[-2,4,3]], b2=(-1).
Output = -2*1+4*0+3*0-1 = -3.
If the externally fitted target mean is 50 mph and SD is 10 mph, the raw output is -3*10+50=20 mph. A negative standardized output is legitimate. These hand-calculated synthetic parameters are not fitted traffic models.

## Interface and safeguards

forward(standardizedInput) returns ForwardResult with z1, a1 and prediction, allowing future backpropagation to reuse intermediate results. The input is kept by the caller. The function is const and no hidden state is mutated. setParameters accepts a value copy, validates all shapes and finite values using shared matrixColumns and validateVector, and moves the new arrays only after success. Failed validation preserves old parameters. The architecture and initialization seed are unchanged by replacement; the seed describes initialization, not manually installed weights.

predictRaw(rawInput, scaler) accepts an externally fitted const Standardizer; it calls scaleFeatures, forward and inverseTarget. It never refits, owns no scaler and cannot establish whether a caller supplied training-only statistics; later training code must enforce that. No speed clipping or validity claim is made for untrained predictions. Incorrect sizes, empty arrays, ragged matrices and nonfinite inputs are rejected. Checked matrix-vector products and vector additions reject arithmetic overflow before ReLU can hide it; the inverse scaler also rejects overflow. Shared math utilities remain unchanged.

## Complexity

Forward time O(hd+h), including finite and dimension checks; O(h) additional working/output space for hidden arrays and scalar output. Raw inference additionally uses O(d) time and space for standardized inputs. Parameter replacement takes O(hd+h) time and extra space for the copy before committing. Stored parameters O(hd+h). No timing benchmark claimed.

## Verification procedure

CMake registers test_neural_forward separately from initialization tests. Run ctest --test-dir build --output-on-failure and build/test_neural_forward. Both full baseline reports and full historical routing diagnostics are verified through the existing full-data workflow; no dataset-level neural experiment is performed. Actual execution evidence is recorded after CI. Windows and cross-library reproducibility remain unverified; physical route geometry limitation remains.
