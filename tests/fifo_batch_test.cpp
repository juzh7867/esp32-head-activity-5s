#include <cassert>
#include "../src/fifo_batch.h"
int main() {
  assert(planFifoBatch(0).frames == 0);
  assert(planFifoBatch(11).frames == 0);
  assert(planFifoBatch(12).frames == 1);
  assert(planFifoBatch(107).frames == 8 && !planFifoBatch(107).morePending);
  assert(planFifoBatch(108).frames == 8 && planFifoBatch(108).morePending);
  // 25 queued samples are read in order as 8 + 8 + 8 + 1, without a discard.
  unsigned remaining=25, read=0, batches=0;
  while (remaining) {
    const auto batch=planFifoBatch(remaining*FIFO_FRAME_BYTES);
    assert(batch.frames>0 && batch.frames<=MAX_FIFO_FRAMES);
    remaining-=batch.frames; read+=batch.frames; ++batches;
    assert(batch.morePending == (remaining>0));
  }
  assert(read==25 && batches==4);
}
