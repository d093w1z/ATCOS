#include <string>
#include <vector>

#include "atcos.hpp"

int main(int argc, char** argv)
{
    ATCOSApp game(argv[0], std::vector<std::string>(argv + 1, argv + argc));
    game.RunLoop();
}
