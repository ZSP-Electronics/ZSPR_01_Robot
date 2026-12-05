# system

System-level description of the robot: how the boards and firmware fit together.

* `boards.yaml`: inventory of boards and firmware (ids, source locations, status, connectors)
* `interconnect.yaml`: pin-by-pin board-to-board wiring; checked by `scripts/check_interconnect.py`
* `architecture.md`: block diagram, power path, firmware map
* `protocols.md`: serial/USB protocols and the servo bus
* `open-questions.md`: review findings and unknowns
* `work-log.md`: repo memory, an append-only record of every ask and task (add entries with `scripts/log_task.py`)

Start with `../CLAUDE.md`. When wiring or a protocol changes, update the files here in the same commit.
