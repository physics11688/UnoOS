#include <DataFlashBlockDevice.h>
#include "BoardHAL.h"

BoardHAL board;
uno::Kernel kernel(board);

void setup() { board.begin(); kernel.boot(); }
void loop() { board.poll(kernel); }
