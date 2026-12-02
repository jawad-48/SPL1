# Mathematical foundation — Task 11

The project uses C++17, ordinary vectors and matrices (vector of rows), no external ML libraries. Matrix is an alias, not a class with overloaded operators. The shared Standardizer lives in math_utils and Linear Regression uses it; the existing baseline and routing pipeline remain unchanged in purpose. Neural models are not implemented here.

## Operations and examples
For a=(1,2,3), b=(4,-1,2), addition gives (5,1,5), subtraction (-3,3,1), dot product sum(a_i*b_i)=8. Scalar multiplication by -2 gives (-2,-4,-6).
For A=[[1,2,3],[4,5,6]], A*(1,0,-1)=(-2,-2). Multiplying A by [[7,8],[9,10],[11,12]] gives [[58,64],[139,154]]. Transpose swaps row and column; the outer product of (2,-1) and (3,4,5) gives [[6,8,10],[-3,-4,-5]].

Population mean is sum(x_i)/n. Population variance is sum((x_i-mean)^2)/n; standard deviation is its square root. For (2,4,6,8), mean=5, variance=5, SD=sqrt(5). Constant values return an exact mean and zero variance.

## Standardization
Fit only with training X and y; each column gets its own mean and population SD. z=(x-mean)/SD; inverse target is z*SD+mean. A scale below 1e-12 is replaced with 1. For training features (1,3,5), mean=3 and SD=sqrt(8/3); 5 maps to 2/sqrt(8/3). The same fitted scaler processes validation/test/inference and never refits there. Failed fit invalidates the scaler. Matrix shape, finite inputs and scaling parameters are checked.

The original divide-before-add mean and two-pass squared deviation arithmetic are preserved for nonconstant columns. Constant input gets exact statistics. Extreme values can still overflow intermediate arithmetic (e.g. squared deviation); throw rather than return misleading finite results. This is not arbitrary-precision or a compensated numerical library. Public statistics are retained for compatibility with diagnostics, and callers should not mutate them.

## Linear Regression safeguards
Reuse shared dimension validation, scaler and target inverse. Preserve bias-first accumulation in the hot GD and prediction loops, rather than calling a checked dot product on every training sample. Preserve the half-MSE loss and gradient arithmetic. Normal equations are an optional diagnostic, not the training algorithm; nonfinite intermediate sums/elimination/solutions mark OLS unavailable without replacing caller outputs. Raw GD RMSE overflow is rejected. Near-singular normal equations remain limited by conditioning and the existing pivot tolerance.

## Complexity
Vector operations O(n) time, O(n) output (dot/mean/variance O(1) extra). Matrix-vector O(mn) time, O(m) output. Matrix multiply m-by-k times k-by-n O(mkn) time, O(mn) output; validation O(mk+kn). Transpose O(mn) time and output. Outer product O(mn) time and output. Scaler fit O(nd) time, O(n+d) auxiliary space, transform O(d) time/output, scalar transform O(1). No performance benchmarks claimed.

## Neural Network preparation
For the proposed 6 -> 8 -> 1 model, W1 is 8x6, b1 is length 8, W2 is 1x8 and b2 length 1. Matrix-vector products, vector sums and dot products support affine layers; transpose and outer products support later gradients. No activations, parameter initialization, backpropagation or training implemented yet. Existing feature windows and metrics remain independent.

## Verification
CMake registers test_math_utils; the feature/math-foundation branch triggers both regression and full METR-LA workflows. The latter checks both committed full baseline reports exactly and runs routing diagnostics. Run from repository root: cmake -S . -B build; cmake --build build; ctest --test-dir build --output-on-failure; cmake --build build --target setup_full_data; build/linear_baseline; build/route_diagnostics. Two-day data are regression fixtures only. Physical road-topology caveat remains. Linux CI results must be checked before integration; Windows not independently verified.

## Executed verification

Implementation commit 661cfb27e88535e6975f637be95185134203e36a. Linux GitHub Actions [regression run 46890250898](https://github.com/jawad-48/SPL1/actions/runs/46890250898) and [full experiment 46890250959](https://github.com/jawad-48/SPL1/actions/runs/46890250959) both succeeded. All 14 CTest suites passed in both workflows. The new mathematical test executable reported 46 passed, 0 failed. No compiler warning or error lines were observed in either log. Both full baseline reports matched their committed reference text exactly: 15-minute test MAE/RMSE 3.9172/6.3416 mph (persistence 4.0806/6.7754), 30-minute 4.8031/7.6743 mph (persistence 4.8812/8.2678). The full routing diagnostic matched the Task 10B log exactly: 10280 origins and 308400 comparisons. Default routing demo R2 to R3 ETA 3.474 minutes with second-best waypoint R2 to R3 direct. No Windows or speed benchmark claim.
