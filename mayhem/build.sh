#!/usr/bin/env bash
#
# mayhem/build.sh — build open.mp's fuzz harnesses and the known-answer self-test.
#
# The full server build needs Conan 2 to fetch openssl/icu/sqlite/... at configure time; the code
# these harnesses reach needs none of that, so the sources are compiled directly with the same
# language flags and defines the upstream CMake uses:
#   * Shared/Network (NetworkBitStream + Huffman string encoding) + Shared/NetCode headers + SDK headers
#     -> fuzz_netcode
#   * lib/pawn/source/amx (the "pawn-runtime" static library from lib/CMakeLists.txt, same defines)
#     -> fuzz_amx
#   * Server/Components/NPCs/Playback/record_manager.cpp + the network objects -> fuzz_npc_record
#   * Server/Components/Pawn/format.cpp (+ utils.hpp's inline `format` native) + the AMX runtime
#     -> fuzz_pawn_format
#   * lib/RakNet (SAMPRakNet decrypt/cookies + RakPeer + ReliabilityLayer) + the legacy Query
#     handler -> fuzz_raknet
# Runs as `mayhem` in /mayhem; offline and re-runnable (everything is rebuilt from the tree each run).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${STANDALONE_FUZZ_MAIN:?STANDALONE_FUZZ_MAIN must be set (the base image provides it)}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
M="$SRC/mayhem"

# Upstream language flags (CMakeLists.txt: CMAKE_CXX_FLAGS / CMAKE_C_FLAGS, SDK/CMakeLists.txt).
CXXSTD="-std=gnu++17 -fno-sized-deallocation -Wno-register -pthread -msse2 -mfpmath=sse"
CSTD="-pthread"
# The network code and the AMX runtime are built the way upstream ships them
# (docker/build_ubuntu-22.04 builds RelWithDebInfo, i.e. -DNDEBUG), so the harnesses hit what the
# released server does: NetworkBitStream::ReadBits starts with a debug-only
# assert(numberOfBitsToRead > 0) immediately followed by the release-mode
# `if (numberOfBitsToRead <= 0) return false;`, and the AMX header/table consistency asserts
# (amx_NumPubVars, expand, ...) are likewise absent from the shipped server, which goes on and runs
# the code after them -- where ASan sees any real out-of-bounds access.
REL_NDEBUG="-DNDEBUG"
NET_NDEBUG="$REL_NDEBUG"
INC_NET="-I$SRC/SDK/include -I$SRC/SDK/lib/glm -I$SRC/SDK/lib/robin-hood-hashing/src/include \
 -I$SRC/SDK/lib/span-lite/include -I$SRC/SDK/lib/string-view-lite/include \
 -I$SRC/Shared/Network -I$SRC/Shared/NetCode"
AMXDIR="$SRC/lib/pawn/source/amx"
INC_AMX="-I$SRC/lib/pawn/source -I$AMXDIR -I$SRC/lib/pawn/source/linux"
# lib/CMakeLists.txt pawn-runtime definitions, exactly: -DOVERWRITE_AMX_REGISTER and no
# AMX_XXXPUBLICS/AMX_ALLOT, because the Pawn component supplies its own amx_Register,
# amx_NumPublics/GetPublic/FindPublic and amx_Allot/Release (Script/Script.cpp, which needs the whole
# server SDK + Conan deps). mayhem/harnesses/amx_server_impl.cpp carries copies of those bodies.
AMX_DEFS="-DHAVE_UNISTD_H -DHAVE_INTTYPES_H -DHAVE_STDINT_H -DHAVE_ALLOCA_H -DLINUX \
 -DOVERWRITE_AMX_REGISTER -DFLOATPOINT -DAMX_STRING_LIB -DsNAMEMAX=63 -DPAWN_CELL_SIZE=32 \
 -DAMX_FILENO_CHECKS -DAMX_NODYNALOAD \
 -DAMX_ALIGN -DAMX_CLEANUP -DAMX_CLONE -DAMX_DEFCALLBACK -DAMX_FLAGS -DAMX_GETADDR \
 -DAMX_INIT -DAMX_MEMINFO -DAMX_NAMELENGTH -DAMX_NATIVEINFO -DAMX_PUSHXXX \
 -DAMX_RAISEERROR -DAMX_REGISTER -DAMX_SETCALLBACK -DAMX_SETDEBUGHOOK \
 -DAMX_XXXNATIVES -DAMX_XXXPUBVARS -DAMX_XXXSTRING -DAMX_XXXTAGS -DAMX_XXXUSERDATA -DAMX_UTF8XXX"
NET_SRCS=("$SRC/Shared/Network/bitstream.cpp" "$SRC"/Shared/Network/Encoding/*.cpp)
AMX_SRCS=(amx.c amxargs.c amxaux.c amxcons.c amxcore.c amxfile.c amxstring.c amxtime.c amxfloat.c ../linux/getch.c)

# compile_libs <objdir> <extra flags...>: objects for both libraries into <objdir>
compile_libs() {
  local od="$1"; shift
  rm -rf "$od"; mkdir -p "$od"
  local pids=() s
  for s in "${NET_SRCS[@]}"; do
    $CXX $CXXSTD $NET_NDEBUG $INC_NET "$@" -c "$s" -o "$od/net_$(basename "$s" .cpp).o" & pids+=($!)
  done
  for s in "${AMX_SRCS[@]}"; do
    $CC $CSTD $REL_NDEBUG $INC_AMX $AMX_DEFS -Wno-unused-function "$@" -c "$AMXDIR/$s" -o "$od/amx_$(basename "$s" .c).o" & pids+=($!)
  done
  $CXX $CXXSTD $REL_NDEBUG $INC_AMX $AMX_DEFS "$@" -c "$M/harnesses/amx_server_impl.cpp" \
    -o "$od/amx_zz_server_impl.o" & pids+=($!)
  for p in "${pids[@]}"; do wait "$p"; done
}

# 1) Sanitized + instrumented project objects and harnesses.
FZ="$M/build-fuzz"
compile_libs "$FZ" $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$M/lsan_off.cc" -o "$FZ/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$FZ/standalone_main.o"
$CXX $CXXSTD $NET_NDEBUG $INC_NET $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1 \
  -c "$M/harnesses/fuzz_netcode.cpp" -o "$FZ/fuzz_netcode.o"
$CXX $CXXSTD $INC_AMX $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1 \
  -c "$M/harnesses/fuzz_amx.cpp" -o "$FZ/fuzz_amx.o"
# NPCs component recording loader (record_manager.cpp) on top of the network objects.
$CXX $CXXSTD $NET_NDEBUG $INC_NET -I$SRC $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1 \
  -c "$SRC/Server/Components/NPCs/Playback/record_manager.cpp" -o "$FZ/npc_record_manager.o"
$CXX $CXXSTD $NET_NDEBUG $INC_NET -I$SRC $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1 \
  -c "$M/harnesses/fuzz_npc_record.cpp" -o "$FZ/fuzz_npc_record.o"
# Pawn component `format` native (utils.hpp pawn_format -> format.cpp atcprintf) on the AMX runtime.
INC_PAWN="$INC_NET $INC_AMX -I$SRC/lib -I$SRC"
$CXX $CXXSTD $INC_PAWN -DPAWN_CELL_SIZE=32 -DHAVE_STDINT_H -DLINUX $SANITIZER_FLAGS $DEBUG_FLAGS \
  -fsanitize=fuzzer-no-link -O1 -c "$SRC/Server/Components/Pawn/format.cpp" -o "$FZ/pawn_format.o"
$CXX $CXXSTD $INC_PAWN -DPAWN_CELL_SIZE=32 -DHAVE_STDINT_H -DLINUX $SANITIZER_FLAGS $DEBUG_FLAGS \
  -fsanitize=fuzzer-no-link -O1 -c "$M/harnesses/fuzz_pawn_format.cpp" -o "$FZ/fuzz_pawn_format.o"
# lib/RakNet (the CMake `raknet` target's sources + defines) + the legacy Query handler. Only the UBSan
# `alignment` check is relaxed here: RakNet and Query read/write packet fields through casted
# pointers at odd offsets (SAMPRakNet.cpp:719 on every connection request, query.cpp:21 on every
# reply buffer), which would halt every run; ASan and the rest of UBSan stay on and halting.
RAK="$SRC/lib/RakNet"
INC_RAK="$INC_NET -I$RAK/Include -I$RAK/Include/raknet -I$RAK -I$SRC"
RAK_FLAGS="$CXXSTD -DRAKNET_LEGACY -DPACKETS_PER_TICK=3 $INC_RAK $SANITIZER_FLAGS -fno-sanitize=alignment \
 $DEBUG_FLAGS -fsanitize=fuzzer-no-link -O1"
RAK_SRCS=("$RAK"/Source/*.cpp "$RAK/SAMPRakNet.cpp" "$SRC/Server/Components/LegacyNetwork/Query/query.cpp")
pids=()
for s in "${RAK_SRCS[@]}"; do
  case "$s" in *_findfirst.cpp) continue ;; esac   # Windows-only, not in the CMake source list
  $CXX $RAK_FLAGS -c "$s" -o "$FZ/rak_$(basename "$s" .cpp).o" & pids+=($!)
done
for p in "${pids[@]}"; do wait "$p"; done
$CXX $RAK_FLAGS -c "$M/harnesses/fuzz_raknet.cpp" -o "$FZ/fuzz_raknet.o"
NET_OBJS=("$FZ"/net_*.o); AMX_OBJS=("$FZ"/amx_*.o); RAK_OBJS=("$FZ"/rak_*.o)
for t in fuzz_netcode fuzz_amx fuzz_npc_record fuzz_pawn_format fuzz_raknet; do
  case "$t" in
    fuzz_netcode) objs=("${NET_OBJS[@]}") ;;
    fuzz_amx) objs=("${AMX_OBJS[@]}") ;;
    fuzz_npc_record) objs=("$FZ/npc_record_manager.o" "${NET_OBJS[@]}") ;;
    fuzz_pawn_format) objs=("$FZ/pawn_format.o" "${AMX_OBJS[@]}") ;;
    fuzz_raknet) objs=("${RAK_OBJS[@]}") ;;
  esac
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$FZ/$t.o" "${objs[@]}" "$FZ/lsan_off.o" \
    -pthread -lm -o "$SRC/$t"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$FZ/standalone_main.o" "$FZ/$t.o" "${objs[@]}" "$FZ/lsan_off.o" \
    -pthread -lm -o "$SRC/$t-standalone"
done

# 2) Known-answer self-test with the project's normal flags (no sanitizers), run by test.sh.
TS="$M/build-test"
compile_libs "$TS" -O2 $COVERAGE_FLAGS
$CXX $CXXSTD $NET_NDEBUG $INC_NET $INC_AMX -O2 $COVERAGE_FLAGS "$M/selftest/omp_selftest.cpp" \
  "$TS"/net_*.o "$TS"/amx_*.o -pthread -lm $COVERAGE_FLAGS -o "$TS/omp_selftest"
echo "build.sh: done"
