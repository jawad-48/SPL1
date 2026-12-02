# Neural Network initialization — Task 12

## Scope and architecture

A small, single-hidden-layer feedforward regression network, independent of traffic loading and routing. The default is 6 -> 8 -> 1. Six inputs are the most recent readings of ONE sensor, not six different sensors. Each future sensor model has its own parameters. Hidden activation will be ReLU; output will be linear. Neither activation nor forward propagation nor training is implemented in Task 12.

| Parameter | Dimensions | Count |
|---|---|---:|
| W1 | 8 x 6 | 48 |
| b1 | 8 | 8 |
| W2 | 1 x 8 | 8 |
| b2 | 1 | 1 |

Total 65. With d inputs and h hidden neurons, count = hd + h + h + 1. For d=3,h=4, count=21. Input and hidden sizes are configurable integers in [1,1024], an explicit practical allocation bound; the output remains one because speed and the shared target scaler are scalar. The largest supported model contains 1,050,625 parameters, not a recommended forecasting architecture.

## Initialization

All-zero weights would preserve hidden-neuron symmetry. Arbitrary random ranges ignore fan-in and can yield poor signal scales. A symmetric uniform distribution on [-a,a] has theoretical mean zero and variance a^2/3.

Hidden weights use He/Kaiming uniform, a=sqrt(6/d), equivalent to variance 2/d, compensating in expectation for rectification of roughly half the squared signal under symmetric independent assumptions. For d=6, a=1 and variance=1/3. Linear output uses Glorot uniform, a=sqrt(6/(h+1)), variance=2/(h+1); for h=8 the bound is sqrt(2/3) ~0.8165. This is a reasonable starting scale, not a guarantee of training convergence or accuracy. Zero biases are appropriate when random weights break symmetry.

References: He et al. (2015), Delving Deep into Rectifiers, https://openaccess.thecvf.com/content_iccv_2015/html/He_Delving_Deep_into_ICCV_2015_paper.html ; Glorot and Bengio (2010), Understanding the difficulty of training deep feedforward neural networks, https://proceedings.mlr.press/v9/glorot10a.html .

## Determinism and interface

NeuralNetwork accepts NeuralConfig {inputSize, hiddenSize, seed}; default seed 42. A fresh std::mt19937 engine is seeded once per initialization and passed to std::uniform_real_distribution<double> for both layers, so successive weights consume different draws. Same config gives identical arrays in the tested build environment; cross-standard-library floating-point sequences are not promised. Invalid dimensions throw before allocation and preserve previous state. Valid reinitialization replaces all parameters. Getters are read-only. Shared Vector, Matrix and Standardizer remain in math_utils; no scaler fitting or data access occurs here. Task 13 will establish forward computation and a validated mechanism for supplying known parameters for tests.

Example: NeuralNetwork net({3,4,17}); net.parameterCount() returns 21; net.initialize({6,8,42}) resets to the default shape.

## Complexity and limitations

Initialization takes O(hd+h) time and stored parameters; parameterCount walks the matrix row sizes in O(h) time and O(1) auxiliary space. Reinitialization temporarily holds both old and new arrays for failure safety. No model accuracy or training result is claimed. No Windows or cross-library reproducibility test is claimed. The existing waypoint routing limitation remains.

## Verification procedure

Build via CMake; run ctest --test-dir build --output-on-failure and build/test_neural_network. Structural checks use exact known dimensions and parameter counts, bounds, seed reproducibility, invalid input and reset behavior. A fixed 512-seed pooled sample checks approximate distribution mean and variance, not single-layer exact sample statistics. Full experiment verifies both existing 119-day baseline reports, routing diagnostics and all regression suites. Actual execution evidence is to be recorded after CI.

## Executed verification

Implementation fe3063d1f9103abef4b58f301248c52f5ea130dc. Linux [regression workflow 46897026760](https://github.com/jawad-48/SPL1/actions/runs/46897026760) and [full experiment 46897026693](https://github.com/jawad-48/SPL1/actions/runs/46897026693) completed successfully. All 15 CTest suites passed in both runs; 31 neural initialization checks and 46 math checks passed, zero failures. No compiler warning or error lines were observed. Both full baseline reports matched their reference text exactly (15-minute test LR MAE/RMSE 3.9172/6.3416 mph, 30-minute 4.8031/7.6743 mph). The full historical routing diagnostic matched the Task 11 report exactly, 10280 origins and 308400 independent comparisons; default demo ETA 3.474 minutes and second-best waypoint sequence R2->R3. No neural training or dataset-level neural accuracy measured.
