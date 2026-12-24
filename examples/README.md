# Examples

One Jupyter notebook per use case, one for a problem of your own written in Python
([`modeling.ipynb`](modeling.ipynb), see [Going further](#going-further)), two moves in C++ to load into the
installed package ([`moves/`](moves)) and one C++ program for contributors,
[`extending/tutorial.cpp`](extending/tutorial.cpp) (see [Going further](#going-further)). Each notebook builds a fictional problem from Python objects, solves
it with optimaru, draws the result, and then changes the rules to show what happens. The notebooks
are saved with their outputs, so you can read them on GitHub without running anything.

## Run them

```bash
pip install "optimaru>=0.13.0" matplotlib jupyter
jupyter lab
```

Or open one in Colab from the tables below: its first code cell installs optimaru and matplotlib when
optimaru is missing, and does nothing where it is installed.

Requires Python 3.11+ and optimaru 0.5.1 or later; the vehicle-routing and pickup-delivery notebooks
need 0.6.0 or later, which takes depots and travel profiles, the last section of the order-picking
notebook ("Another warehouse") needs 0.9.0 or later, which takes the layout, and the box-sizing and
container-loading notebooks need 0.9.0 or later, the first release with `optimaru.box_sizing` and
`optimaru.container_loading`, and the school-timetabling notebook needs 0.13.0 or later, the
release whose school-timetabling Python API it uses. Each notebook
stands alone, so you can download a single file and run it.

Most solves stop on a time limit, so your scores and charts can differ a little from the saved outputs,
depending on your machine. The saved outputs come from optimaru 0.5.1 (the two routing notebooks: 0.6.0;
the last section of the order-picking notebook, box sizing and container loading: the checkouts that
added them, before 0.9.0) on macOS (Apple silicon).
Regenerate them there, so that a re-run changes only what the engine changed. On another platform the
same seed can take a different path, even in a solve with a step limit.

## Where to start

New to optimaru? Start with [`vehicle-routing.ipynb`](vehicle-routing.ipynb). It is the most fully
explained notebook, and the others follow the same outline:

1. Describe the problem as Python objects.
2. Solve it and read the score.
3. Visualize the solution in the form the domain uses: a map, a Gantt chart, a timetable.
4. Check the result without relying on the solver.
5. Change the rules with constraint plugins, without touching the solver. Every constraint has a
   `*_cost` name and the same five knobs: `weight`, `level`, `exponent`, and `offset` / `clip`, which
   shift the shaping. A constraint may be picked several times, each pick with its own knobs, and
   `constraint_info()` lists the defaults. The notebooks write each pick as a class call, such as
   `VehicleCapacityCost()` or `TravelTimeCost(weight=10)`; the ready-made `vehicle_capacity_cost` is the
   same as `VehicleCapacityCost()`. [`vehicle-routing.ipynb`](vehicle-routing.ipynb) shows `x² + x³`
   built from two picks, and a threshold offset next to the literal formula, which stays off hard
   rules.
6. Try a what-if, then restart the search from an existing solution.

## Notebooks

### Routing and logistics

| Notebook | The question it answers | |
| --- | --- | --- |
| [Vehicle routing](vehicle-routing.ipynb) | Which truck serves which customer, in what order, within capacity and time windows? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/vehicle-routing.ipynb) |
| [Pickup and delivery](pickup-delivery.ipynb) | How do you route vehicles when every order has a pickup that must come before its dropoff? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/pickup-delivery.ipynb) |
| [Order picking](order-picking.ipynb) | How do trolleys walk a warehouse to collect the items of many orders? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/order-picking.ipynb) |
| [Facility location](facility-location.ipynb) | Which facilities should open, and which consumers should each one serve? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/facility-location.ipynb) |

### Scheduling

| Notebook | The question it answers | |
| --- | --- | --- |
| [Employee scheduling](employee-scheduling.ipynb) | Who works which shift, given coverage, skills and rest rules? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/employee-scheduling.ipynb) |
| [Flight crew scheduling](flight-crew-scheduling.ipynb) | Which crew member takes each seat on each flight? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/flight-crew-scheduling.ipynb) |
| [Maintenance scheduling](maintenance-scheduling.ipynb) | When does each job run, and which crew does it? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/maintenance-scheduling.ipynb) |
| [Project job scheduling](project-job-scheduling.ipynb) | How do you sequence the jobs of several projects on shared resources? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/project-job-scheduling.ipynb) |
| [Semiconductor scheduling](semiconductor-scheduling.ipynb) | Which machine runs each lot operation, and when? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/semiconductor-scheduling.ipynb) |
| [Food packaging](food-packaging.ipynb) | In what order should each production line run its jobs, given cleaning time between products? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/food-packaging.ipynb) |
| [Task assigning](task-assigning.ipynb) | Which employee takes each task, and in what order? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/task-assigning.ipynb) |
| [Meeting scheduling](meeting-scheduling.ipynb) | When and where does each meeting happen, so that the people who need to attend can? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/meeting-scheduling.ipynb) |

### Timetabling

| Notebook | The question it answers | |
| --- | --- | --- |
| [School timetabling](school-timetabling.ipynb) | When does each class meet each teacher during the week? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/school-timetabling.ipynb) |
| [Conference scheduling](conference-scheduling.ipynb) | Which timeslot and room does each talk get? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/conference-scheduling.ipynb) |
| [Sports league scheduling](sports-league-scheduling.ipynb) | Who plays whom in each round, and at home or away? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/sports-league-scheduling.ipynb) |
| [Tournament scheduling](tournament-scheduling.ipynb) | Which teams play on which court each day, fairly? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/tournament-scheduling.ipynb) |

### Allocation and packing

| Notebook | The question it answers | |
| --- | --- | --- |
| [Bed allocation](bed-allocation.ipynb) | Which bed does each patient get for their stay? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/bed-allocation.ipynb) |
| [Bin packing](bin-packing.ipynb) | What is the smallest number of bins that holds every item? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/bin-packing.ipynb) |
| [Box sizing](box-sizing.ipynb) | Which few box sizes should a warehouse stock, so that it ships the least air? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/box-sizing.ipynb) |
| [Container loading](container-loading.ipynb) | Where does every box stand: on which pallet, in which carton, and in what order into the van? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/container-loading.ipynb) |
| [Knapsack](knapsack.ipynb) | Which items give the most value within a weight limit? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/knapsack.ipynb) |
| [Assembly-line balancing](assembly-line-balancing.ipynb) | How do you split ordered tasks across as few stations as possible? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/assembly-line-balancing.ipynb) |
| [Quadratic assignment](quadratic-assignment.ipynb) | Where should each facility go, so that heavy flows travel short distances? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/quadratic-assignment.ipynb) |
| [Max-cut](max-cut.ipynb) | How do you split a graph in two to maximize the weight of the edges between the sides? | [![Open in Colab](https://colab.research.google.com/assets/colab-badge.svg)](https://colab.research.google.com/github/optimaru/optimaru/blob/main/examples/max-cut.ipynb) |

## Going further

- [`modeling.ipynb`](modeling.ipynb): a problem none of the use cases covers, written in Python
  with `optimaru.modeling` (a knapsack and a vehicle routing problem rebuilt and checked against
  the use cases, then routing under uncertain travel times scored by the CVaR of its lateness).
  It needs a release with `optimaru.modeling`; its outputs come from the checkout that added it.
  The guide is [`docs/modeling.md`](../docs/modeling.md).
- [`moves/knapsack_moves.cpp`](moves/knapsack_moves.cpp) and
  [`moves/vehicle_routing_moves.cpp`](moves/vehicle_routing_moves.cpp), walked through in
  [`docs/move-libraries.md`](../docs/move-libraries.md): moves of your own in C++, which
  `optimaru.moves.build` compiles and loads into the installed package.
- [`extending/tutorial.cpp`](extending/tutorial.cpp), walked through in
  [`docs/extending-step-by-step.md`](../docs/extending-step-by-step.md): a constraint from the easiest
  way to write it to the fastest, then a move, on a toy problem that builds with the engine alone.
- [`docs/extending.md`](../docs/extending.md) explains how to add a move, change the construction
  heuristic, or add a hard or soft cost.
- Each use case's guide in [`docs/use-cases/`](../docs/use-cases) covers its usage and how to extend it.
