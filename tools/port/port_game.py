"""The game a port script works on: every script of this folder takes --game x1, x2 or x3."""
import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LABELS = {"x1": "Episode I", "x2": "Episode II", "x3": "Episode III"}


def take_game():
    """Removes --game NAME from the arguments and returns NAME."""
    if "--game" not in sys.argv or sys.argv.index("--game") + 1 >= len(sys.argv):
        sys.exit("give the game: --game x1, x2 or x3")
    at = sys.argv.index("--game")
    name = sys.argv[at + 1]
    del sys.argv[at:at + 2]
    if name not in LABELS or not os.path.isdir(os.path.join(REPO, "games", name)):
        sys.exit(f"no game module '{name}' under games/")
    return name


GAME = take_game()
ROOT = os.path.join(REPO, "games", GAME)
LABEL = LABELS[GAME]
