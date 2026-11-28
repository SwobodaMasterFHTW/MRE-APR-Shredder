# Launch file
# Severin Swoboda

./odom-parser &
./scan-parser &
./manual-control &
./control &

# Ctrl+C stops all three
trap 'kill $(jobs -p) 2>/dev/null; wait' INT TERM
wait