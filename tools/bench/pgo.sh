#!/bin/bash
# pgo.sh LABEL [DEMO:MODE[:TTRAM] ...]
# pgo.sh --dist [DEMO:MODE[:TTRAM] ...]
#
# TTDOOM built with gcc 13 and profile-guided optimisation:
#  1. builds it with PGO=gen: a TTDOOM that takes its arguments from
#     ARGS.TXT and writes its profile to PGO.DAT when a timedemo ends
#     (src/pgo.c, through the hooks in src/pgo.h);
#  2. runs that on the training timedemos, DEMO:MODE as run.sh takes them:
#     by default demo1 and demo2 in low and high detail; F5's faster levels,
#     whose code would otherwise be compiled as never run: demo1:level3
#     (potato), demo2:level4 (potato, plain floors) and demo1:level5 (flat
#     floors and sky); and demo2:low and demo1:high with 4 MB of TT-RAM
#     (TTRAM, run.sh), where walls are drawn without strips. demo3 stays
#     unseen, to check the profile isn't just fitted to its demos. At most
#     six at a time (JOBS for fewer);
#  3. merges their profiles into .gcda files beside the objects
#     (gcov-tool merge-stream, in the toolkit image) and writes in the
#     whole-program summary the stream leaves out (gcdasum.py);
#  4. rebuilds with PGO=use.
#
# LABEL: a benchmark build of this working tree (mkbuild.sh: patched, the
# demos ending at tic 600), as $BENCH/bin/LABEL.TOS.
# --dist: this tree as it is, the demos played in full, into
# dist/mintelf-lto-pgo/TTDOOM.TOS (its build folder keeps the profile).
# With LTO and without FASTCALL (the release's build) the profile is also
# copied to tools/pgo/profile, which is in git: the release workflow has
# no Hatari to record one, and builds with that
# (make ttdoom TOOLCHAIN=mintelf LTO=1 PGO=use PROFILE=tools/pgo/profile).
# Commit it with the source it was recorded from.
#
# LTO=1 by default (LTO=0 for PGO alone); FASTCALL=1 and LINES=200 as the
# Makefile takes them (with LINES=200 the --dist profile goes to
# tools/pgo/profile-200). Needs gcc 13 in the toolkit image
# (STCMD_IMAGE_TAG picks another).
set -eo pipefail
LABEL=$1; shift
RUNS=${*:-demo1:low demo1:high demo2:low demo2:high demo1:level3 demo2:level4 demo1:level5 demo2:low:4 demo1:high:4}
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
BENCH=${BENCH:-$REPO/tmp/bench}
export TOOLCHAIN=mintelf LTO=${LTO:-1} FASTCALL=${FASTCALL:-0} LINES=${LINES:-240} STCMD_NO_TTY=1 STCMD_QUIET=1
MAKEVARS="TOOLCHAIN=mintelf LTO=$LTO FASTCALL=$FASTCALL LINES=$LINES"
# Training runs at the default clock (the counts are the same at any)
unset CLOCK
# The Makefile's folders for this build (VARIANT)
V=mintelf
[ "$LTO" = 1 ] && V=$V-lto
[ "$FASTCALL" = 1 ] && V=$V-fastcall
V=$V-pgo
PROFDIR=tools/pgo/profile
if [ "$LINES" = 200 ]; then V=$V-200; PROFDIR=$PROFDIR-200; fi
mkdir -p "$BENCH/bin"

# 1. The profiling build, as $BENCH/bin/$GEN.TOS for run.sh
if [ "$LABEL" = --dist ]; then
  T=$REPO
  GEN=dist_gen
  cd "$T"
  rm -rf "build/$V" "dist/$V"
  stcmd make ttdoom $MAKEVARS PGO=gen > "$BENCH/build_$GEN.log" 2>&1 \
    || { tail -30 "$BENCH/build_$GEN.log"; exit 1; }
  cp "dist/$V/TTDOOM.TOS" "$BENCH/bin/$GEN.TOS"
else
  GEN=${LABEL}_gen
  PGO=gen "$HERE/mkbuild.sh" "$GEN"
  T=$BENCH/tree_$GEN
fi

# 2. Training runs, in parallel (at most six at a time, as fuzz.sh): each
# writes its drive's PGO.DAT
for r in $RUNS; do
  while [ "$(jobs -rp | wc -l)" -ge "${JOBS:-6}" ]; do sleep 1; done
  IFS=: read -r d m t <<< "$r"
  DEMO=$d TTRAM=${t:-16} TAG=pgo${t:-} "$HERE/run.sh" "$GEN" "$m" > /dev/null &
done
wait

# 3. The .gcda files go where the stream names them: the objects' folder, at
# the path the tree had in the container when it was built
cd "$T"
n=0
for r in $RUNS; do
  IFS=: read -r d m t <<< "$r"
  d=$BENCH/runs/tt_${GEN}_${m}_${d}_pgo${t:-}/hd/PGO.DAT
  [ -s "$d" ] || { echo "no profile from $r ($d)" >&2; exit 1; }
  cp "$d" "build/$V/pgo$n.dat"
  stcmd m68k-atari-mintelf-gcov-tool merge-stream "build/$V/pgo$n.dat"
  n=$((n + 1))
done
python3 -I "$HERE/gcdasum.py" $n build/$V/*.gcda

# 4. Rebuild with them: the objects and program go, the profiles stay
rm -f build/$V/*.o "dist/$V/TTDOOM.TOS"
if [ "$LABEL" = --dist ]; then
  stcmd make ttdoom $MAKEVARS PGO=use > "$BENCH/build_dist.log" 2>&1 \
    || { tail -30 "$BENCH/build_dist.log"; exit 1; }
  echo "built $T/dist/$V/TTDOOM.TOS"
  if [ "$LTO" = 1 ] && [ "$FASTCALL" != 1 ]; then
    rm -rf "$PROFDIR"; mkdir -p "$PROFDIR"
    cp build/$V/*.gcda "$PROFDIR/"
    echo "profile in $PROFDIR ($(ls "$PROFDIR" | wc -l | tr -d ' ') files)"
  fi
else
  stcmd make ttdoom $MAKEVARS PGO=use > "$BENCH/build_$LABEL.log" 2>&1 \
    || { tail -30 "$BENCH/build_$LABEL.log"; exit 1; }
  cp "dist/$V/TTDOOM.TOS" "$BENCH/bin/$LABEL.TOS"
  stcmd m68k-atari-mintelf-nm -n "dist/$V/TTDOOM.TOS" 2>/dev/null | grep -v ST_WORKING > "$BENCH/nm_$LABEL.txt"
  echo "built $BENCH/bin/$LABEL.TOS"
fi
