# MRE-APR-Shredder

## Notes for Developers
* Ubuntu 24.04 as operating system
* Data sharing via Shared Memory / Semaphores for the race condition
* Update new files and includes in 
    * Makefile
    * start.sh

## Compile and start
Current solution: 
* Compile via Makefile: `make`
* Update executable once: `chmod +x start.sh` 
* Launch the executable: `./start.sh`
* Kill all programs with: CTRL + C
* Cleanup afterwards: `make clean`

## Leave questions here:
* General architecture? How do we start the overall process/individual programs? How do they communicate? What if one stops?
* What if something is not ready (Shared Memory, Semaphores, TCP, ...)? -> Include timed loops to check for updates?