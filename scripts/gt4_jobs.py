"""Shared by the GT4 build scripts: one job per car model that survives an interruption and does not hang."""
from concurrent.futures import ProcessPoolExecutor
from itertools import repeat
import hashlib
import json
import os
from pathlib import Path
import subprocess


def default_workers():
    """As many at a time as the processor and the free memory allow, 4 where nothing is known."""
    cores = os.cpu_count() or 4
    memory = 2.4
    if os.name == 'nt':
        import ctypes
        class Status(ctypes.Structure):
            _fields_ = [('size', ctypes.c_ulong), ('load', ctypes.c_ulong)] + [
                (name, ctypes.c_ulonglong) for name in ('total', 'free', 'a', 'b', 'c', 'd', 'e')]
        status = Status(size=ctypes.sizeof(Status))
        if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status)):
            memory = status.free/2**30
    return max(min(cores, 8, int(memory/.6)), min(cores, 4), 2)


def row_path(output, parent):
    return output/'rows'/(hashlib.sha256(parent.encode()).hexdigest()[:24]+'.json')


def run_tool(arguments, **options):
    """subprocess.run with captured output; a tool that stops answering is started again."""
    for attempt in range(3):
        try:
            return subprocess.run(arguments, capture_output=True, timeout=300, **options)
        except subprocess.TimeoutExpired:
            print('No answer, starting again:', arguments[0], flush=True)
    raise RuntimeError(f'{arguments[0]} does not answer')


def _job(build, job, args):
    path = row_path(args.output, job[0])
    try:
        row = json.loads(path.read_text(encoding='utf-8'))
        if row['parent'] == job[0]:
            return row  # finished before an interruption
    except (OSError, ValueError, KeyError, TypeError):
        pass
    row = build(job, args)
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix('.tmp')
    temporary.write_text(json.dumps(row), encoding='utf-8')
    temporary.replace(path)
    return row


def run_jobs(build, jobs, args):
    """Results in the order of the jobs. Processes, because most of the work is Python and threads take turns."""
    jobs = list(jobs)
    if args.workers <= 1 or len(jobs) <= 1:
        yield from map(_job, repeat(build), jobs, repeat(args))
        return
    with ProcessPoolExecutor(min(args.workers, len(jobs))) as pool:
        yield from pool.map(_job, repeat(build), jobs, repeat(args))
