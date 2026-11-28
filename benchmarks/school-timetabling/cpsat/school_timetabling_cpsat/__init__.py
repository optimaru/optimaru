"""Engine vs CP-SAT comparison for school-timetabling.

Unlike most use cases, the CP-SAT reference of the canonical model is ``teacher_scheduling``,
the other package of this project. ``benchmark`` is the comparison every use case has
(``school-timetabling-compare``, the shared runner of ``cpsat_plugins.benchmark`` on the
canonical model, rescored by ``validator``); ``quickstart_compare`` is the quickstart model's
track (``school-timetabling-quickstart-compare``) and ``partial_compare`` partial timetabling
(``school-timetabling-partial-compare``). ``evaluate``, ``cpsat_quickstart`` and
``gen_quickstart`` are the quickstart track's evaluator, CP-SAT model and instance generator,
``gen_canonical`` the canonical instance generator, each also runnable as
``python -m school_timetabling_cpsat.<module>``. Importing this package imports neither the
engine nor OR-Tools, so the quickstart track runs without the engine extension.
"""
