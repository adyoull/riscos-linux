/* the entry point of an x86-64 program: sets up the gate and calls main.
   Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE). */
#include "rox.h"
struct rox_gate *rox_gate;
extern int main (void);
int
rox_start (struct rox_gate *g)
{
  rox_gate = g;
  return main ();
}
