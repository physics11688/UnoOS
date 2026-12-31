import gc
import time
import _unoos
import unoos_board
from unoos_link import Link


def run(board=None):
    board = board or unoos_board.Board()
    link = Link(board)
    board.link = link
    _unoos.boot(board)
    while True:
        try:
            _unoos.step()
            link.tick()
            time.sleep_ms(2)
        except (MemoryError, KeyboardInterrupt):
            gc.collect()  # the system goes on, whatever a program left behind
