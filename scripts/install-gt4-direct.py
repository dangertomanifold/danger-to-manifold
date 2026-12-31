"""Install a finished GT4 conversion into the runtime on the same PC, without a bundle in between.

The files are the same as in a bundle (package-quest-gt4.py collects and checks them). On the same drive they
are linked, not copied; the conversion stays usable until the caller deletes it. Previous assets are kept."""
import argparse
import importlib.util
import os
from pathlib import Path
import shutil
import time
import uuid


def module(name, file):
    spec = importlib.util.spec_from_file_location(name, Path(__file__).with_name(file))
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


def move(a, b):
    """Rename a folder. A scanner may still hold one of its new files for a moment."""
    for wait in (.5, 1, 2, 4, 8, None):
        try:
            return a.rename(b)
        except PermissionError:
            if wait is None:
                raise
            time.sleep(wait)


def install(args):
    linked = module('gt4_pack_install', 'install-gt4-pack.py').linked
    runtime = args.runtime.resolve(strict=True)
    if not (runtime/'simulation/disc.raw2352').is_file():
        raise ValueError('Prepare the simulation disc in this runtime first')
    roots = [Path('modelsets/gt4'), Path('simulation/expansions/gt4')]
    for rel in roots:
        p = runtime
        for part in rel.parts:
            p = p/part
            if linked(p):
                raise ValueError('Model and expansion destinations must not contain links')
        if not p.resolve().is_relative_to(runtime):
            raise ValueError('Destination escapes runtime')
    files, manifest = module('gt4_bundle', 'package-quest-gt4.py').collect(args)
    print(f'GT4 files checked: {len(files)}', flush=True)
    for left in runtime.glob('.gt4-stage-*'):  # an installation that was interrupted here
        if left.is_dir() and not linked(left):
            shutil.rmtree(left)
    own = [args.pack.absolute(), args.simulation_expansion.absolute()]
    token = uuid.uuid4().hex
    stage, backup = runtime/('.gt4-stage-'+token), runtime/'gt4-backups'/token
    if linked(backup.parent):
        raise ValueError('Backup directory must not be a link')
    stage.mkdir()
    made, link = set(), True
    done, old = [], []
    try:
        for count, (name, path) in enumerate(sorted(files.items()), 1):
            target = stage/name
            if target.parent not in made:
                target.parent.mkdir(parents=True, exist_ok=True)
                made.add(target.parent)
            # Files of the program itself are copied: an update may change them.
            if link and any(path.is_relative_to(p) for p in own):
                try:
                    os.link(path, target)
                except OSError:  # another drive, or one without links
                    link = False
            if not target.exists():
                shutil.copyfile(path, target)
            if count % 1000 == 0:
                print(f'GT4 install: {count}/{len(files)} files.', flush=True)
        for rel in roots:
            target = runtime/rel
            if target.exists():
                (backup/rel).parent.mkdir(parents=True, exist_ok=True)
                move(target, backup/rel)
                old.append(rel)
            target.parent.mkdir(parents=True, exist_ok=True)
            move(stage/rel, target)
            done.append(rel)
    except BaseException:
        for rel in reversed(done):
            (stage/rel).parent.mkdir(parents=True, exist_ok=True)
            move(runtime/rel, stage/rel)
        for rel in reversed(old):
            move(backup/rel, runtime/rel)
        raise
    finally:
        shutil.rmtree(stage, ignore_errors=True)
    print(f'GT4 models and catalogues installed: {runtime}', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pack', type=Path, required=True)
    parser.add_argument('--simulation-expansion', type=Path, required=True)
    parser.add_argument('--runtime', type=Path, required=True)
    args = parser.parse_args()
    args.native, args.arcade_expansion = args.pack/'native-v16', None
    install(args)
