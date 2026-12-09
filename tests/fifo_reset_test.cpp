#include <cassert>
#include <cstdint>
#include <vector>
#include "../src/fifo_reset.h"
struct FakeBus {
 uint8_t user=0x48; uint16_t count=96; int calls=0, failAt=-1; bool stuck=false;
 std::vector<uint8_t> writes;
 bool ok() { return ++calls != failAt; }
 bool readUser(uint8_t &v) { if (!ok()) return false; v=user; return true; }
 bool writeUser(uint8_t v) {
   if (!ok()) return false;
   writes.push_back(v);
   if ((v&4) && !(v&0x40) && !stuck) { count=0; v &= ~4; }
   user=v; return true;
 }
 bool readCount(uint16_t &v) { if (!ok()) return false; v=count; return true; }
};
int main() {
 FakeBus b; assert(resetAndEnableFifo(b));
 assert((b.writes == std::vector<uint8_t>{0x08,0x0c,0x48}));
 assert(b.count==0 && (b.user&0x40));
 for(int i=1;i<=6;i++) { FakeBus x; x.failAt=i; assert(!resetAndEnableFifo(x)); }
 FakeBus stuck; stuck.stuck=true; assert(!resetAndEnableFifo(stuck));
}
