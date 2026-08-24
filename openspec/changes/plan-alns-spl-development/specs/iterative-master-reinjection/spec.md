## ADDED Requirements

### Requirement: ALNS-SPL invokes the master during search and at final refinement
The system SHALL support master invocations both during the ALNS search loop and in a final post-search pass with a larger optimization budget.

#### Scenario: Periodic or stagnation trigger fires
- **WHEN** the configured master frequency is reached or the search exceeds the stagnation threshold without improvement
- **THEN** ALNS-SPL invokes the SPL master on the current route pool during the search

#### Scenario: Search completes normally
- **WHEN** the ALNS search loop terminates
- **THEN** ALNS-SPL performs a final master pass before selecting the final returned solution

### Requirement: Improved master solutions can be reinjected into the search
The system SHALL compare each decoded master solution against both the current incumbent and the global best and update search state accordingly.

#### Scenario: Master improves the global best
- **WHEN** a decoded master solution has lower objective value than the best solution seen so far
- **THEN** ALNS-SPL records it as the new global best solution

#### Scenario: Master improves the current search state
- **WHEN** a decoded master solution improves the current ALNS incumbent
- **THEN** ALNS-SPL replaces the current search state with the master solution and continues the search from that state

### Requirement: Reinjection reheats the search in a controlled way
The system SHALL support a partial reheat after reinjecting an improved master solution so that the search can continue exploring from the new incumbent.

#### Scenario: Reinjection triggers reheat
- **WHEN** ALNS-SPL adopts a master solution as the current incumbent during the search
- **THEN** the solver raises the active search temperature according to the configured reheat rule without exceeding the intended initialization scale
