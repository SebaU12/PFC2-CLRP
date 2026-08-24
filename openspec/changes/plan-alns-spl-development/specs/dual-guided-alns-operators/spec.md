## ADDED Requirements

### Requirement: ALNS-SPL exposes dual-guided customer destruction
The system SHALL support a destruction operator that prioritizes customers using LP dual information from the master, while falling back to a baseline operator before any duals are available.

#### Scenario: Duals are not available yet
- **WHEN** the dual-guided customer removal operator is selected before the first successful master solve
- **THEN** the solver falls back to a non-dual baseline removal strategy

#### Scenario: High-dual customers are prioritized
- **WHEN** dual-guided customer removal runs with valid customer dual information
- **THEN** customers with larger dual-guided scores are more likely to be removed for reconstruction

### Requirement: Customer guidance supports dual smoothing
The system SHALL allow customer-destruction guidance to use smoothed customer duals across master invocations when raw LP duals are unstable.

#### Scenario: Small-instance duals fluctuate between master calls
- **WHEN** repeated master invocations produce unstable customer duals on the same instance scale
- **THEN** the solver can guide customer removal using a smoothed dual signal derived from current and previous dual values

### Requirement: ALNS-SPL exposes dual-guided depot closing
The system SHALL support a depot-level destruction operator that uses depot-opening costs and depot-capacity dual tension to choose promising depot closures.

#### Scenario: Depot guidance is available
- **WHEN** dual-guided depot closing runs with valid depot dual information
- **THEN** the operator favors closing higher-cost depots with more slack while protecting strongly capacity-constrained depots

#### Scenario: High-impact depot operator is gated
- **WHEN** the search has not yet reached the intended activation condition for high-impact operators
- **THEN** dual-guided depot closing is not used as a routine early-search perturbation

### Requirement: Dual information also guides route-pool pruning
The system SHALL use reduced-cost logic derived from customer and depot dual variables to rank route columns when the pool exceeds its configured size limit.

#### Scenario: Pool limit is exceeded after duals exist
- **WHEN** the route pool grows beyond its configured maximum size and valid dual information is available
- **THEN** ALNS-SPL ranks columns by reduced-cost criteria and removes weak columns while protecting strategically important ones

#### Scenario: Reduced cost accounts for depot tension
- **WHEN** reduced-cost ranking is computed for a route column assigned to a depot
- **THEN** the ranking uses both customer coverage duals and the dual of the route's depot-capacity constraint instead of customer duals alone

#### Scenario: Pool limit is exceeded before duals exist
- **WHEN** the route pool grows beyond its configured maximum size before any dual information is available
- **THEN** ALNS-SPL uses a non-dual fallback pruning rule to reduce the pool size
