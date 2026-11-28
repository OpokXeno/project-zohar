/* zmod: the modding tool of the program's games (zmod_tool.h, docs/guide/modding.md). */
#include "zmod_games.h"
#include "zmod_tool.h"

int main(int argc, char **argv) {
    const ZGameModule *const *games = nullptr;
    const int count = zmod_project_games(&games);
    return zmod_tool_run(argc, argv, games, count);
}
