#!/data/data/com.tom.rv2ide/files/usr/bin/bash
set +e
SDK="$HOME/android-sdk"
NDK="$SDK/ndk/27.0.12077973"
OUT="/storage/emulated/0/Download/Zero-Tactics-NDK-report.txt"
{
  echo "ZERO-TACTICS NDK DIAGNOSTIC"
  echo "Date: $(date)"
  echo "Architecture: $(uname -m)"
  echo "HOME: $HOME"
  echo "PREFIX: $PREFIX"
  echo
  echo "== SDK / NDK directories =="
  ls -ld "$SDK" "$SDK/ndk" "$NDK" 2>&1
  echo
  echo "== LLVM prebuilt directories =="
  ls -la "$NDK/toolchains/llvm/prebuilt" 2>&1
  echo
  echo "== compiler expected by Android NDK toolchain =="
  ls -la "$NDK/toolchains/llvm/prebuilt/bin/clang++" 2>&1
  echo
  echo "== all clang++ files in NDK =="
  find "$NDK/toolchains/llvm" -name clang++ -type f 2>&1
  echo
  echo "== NDK host tags =="
  ls -la "$NDK/toolchains/llvm/prebuilt" 2>&1
  echo
  echo "== CMake / Ninja =="
  command -v cmake; cmake --version 2>&1 | head -n 2
  command -v ninja; ninja --version 2>&1
} > "$OUT" 2>&1
if [ $? -eq 0 ]; then
  echo "Отчёт сохранён: $OUT"
else
  echo "Не удалось записать в Download. Смотрите файл в папке проекта: $PWD/Zero-Tactics-NDK-report.txt"
fi
