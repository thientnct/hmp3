#!/usr/bin/env bash
# usage: bitexact.sh REF_HMP3 NEW_HMP3 "encoder args" [env for NEW]
set -u
REF=$1; NEW=$2; ARGS=$3; ENVNEW=${4:-}
D=/path/to/work/eval/bitexact
diff=0; n=0
for f in /path/to/work/eval/clips/c*.wav; do
  b=$(basename $f .wav)
  $REF $f $D/$b.ref.mp3 $ARGS -D >/dev/null 2>&1
  env $ENVNEW $NEW $f $D/$b.new.mp3 $ARGS -D >/dev/null 2>&1
  if ! cmp -s $D/$b.ref.mp3 $D/$b.new.mp3; then diff=$((diff+1)); echo "DIFF $b"; fi
  n=$((n+1))
done
echo "args=[$ARGS] env=[$ENVNEW] files=$n differing=$diff"
rm -f $D/*.mp3
