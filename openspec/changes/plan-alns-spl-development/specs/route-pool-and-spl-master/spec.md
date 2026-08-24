## ADDED Requirements

### Requirement: ALNS-SPL maintains a unique route-column pool
The system SHALL maintain an internal pool of route columns generated from ALNS solutions, where each column records its depot, client coverage, route load, and route cost, and duplicate routes are rejected consistently.

#### Scenario: Accepted solution contributes new columns
- **WHEN** ALNS-SPL accepts or records a candidate solution containing routes not yet present in the pool
- **THEN** the solver inserts those routes as new columns with enough metadata to be used by the SPL master

#### Scenario: Duplicate route is observed again
- **WHEN** ALNS-SPL encounters a route already represented in the pool for the same depot and client set
- **THEN** the solver avoids creating a duplicate column entry

### Requirement: ALNS-SPL solves a master over route columns and depot-opening variables
The system SHALL support a set-covering-with-location master problem that selects route columns and depot-opening decisions jointly and decodes the selected solution back into an `EstadoLRP`.

#### Scenario: Master builds a candidate global solution
- **WHEN** the route pool contains sufficient columns to cover customers
- **THEN** the master can produce a decoded `EstadoLRP` using selected routes and depot-opening decisions

#### Scenario: Decoded master solution is normalized before reuse
- **WHEN** the master solution covers a client more than once because of set-covering behavior
- **THEN** the solver removes redundant coverage, recomputes objective value, and validates the decoded `EstadoLRP` before it is reused

### Requirement: Master decoding performs the full cleanup described in the proposal
The system SHALL treat master decoding as incomplete until redundant visits, empty routes, and depot-opening side effects are normalized.

#### Scenario: Cleanup removes empty artifacts
- **WHEN** redundant client coverage is removed from active routes
- **THEN** the solver also removes any route that becomes empty and closes any depot that no longer serves routes before final validation

### Requirement: Master LP and MIP operate on the same pool snapshot
The system SHALL extract LP dual information and solve the corresponding MIP over the same immutable pool snapshot for each master invocation.

#### Scenario: Duals are used after LP relaxation
- **WHEN** the master invocation computes LP dual variables for customer coverage and depot capacity constraints
- **THEN** the subsequent MIP solve uses the same route-column snapshot that produced those duals

#### Scenario: Pool updates happen outside the master snapshot
- **WHEN** new ALNS routes are generated while a master solve is in progress
- **THEN** those routes are excluded from the active master snapshot and considered only in a later invocation

### Requirement: Master solving supports incremental reuse
The system SHALL support incremental master updates and reuse of the previous solution as a warm start across invocations.

#### Scenario: Later master invocation reuses prior solution state
- **WHEN** a new master invocation adds columns after a previous solve
- **THEN** the solver can extend the earlier master solution with default values for new columns and use it as a warm start
