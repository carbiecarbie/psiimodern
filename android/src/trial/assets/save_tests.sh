# The platform and save tests, then a process that ends at every step that
# changes the disk. The same cases as tests/save_store.py.
rm -rf "$PLACE"; mkdir "$PLACE" || exit 1
trap 'cd /; rm -rf "$PLACE"' EXIT
cd "$PLACE"; export TMPDIR="$PLACE"
save="$PROGRAMS/libsave_tests.so"
"$PROGRAMS/libplatform_tests.so" || exit 1
"$save" "$PLACE/faults" || exit 1
for scene in save first recovery settings maps; do
  "$save" "$PLACE/base" prepare $scene || exit 1
  cp -r base all
  "$save" "$PLACE/all" cut $scene 0 > steps || exit 1
  total=$(wc -l < steps)
  [ "$total" -gt 0 ] || exit 1
  n=1
  while [ $n -le $total ]; do
    cp -r base cut
    "$save" "$PLACE/cut" cut $scene $n
    code=$?
    [ $code -ge 20 ] && [ $code -le 23 ] || { echo "$scene step $n ended with $code"; exit 1; }
    "$save" "$PLACE/cut" verify $scene $code || { echo "$scene step $n FAILED"; exit 1; }
    rm -r cut
    n=$((n+1))
  done
  rm -r base all
  echo "$scene: every one of $total steps recovered"
done
