// Street names, one per line, as the app hands them to a synthesizer: keeps
// the recordings and the app on one list of respellings.
// c++ -Iapp/src tools/voice/spoken.cpp app/src/streetname.cpp -o spoken; ./spoken hu < names
#include "streetname.hpp"

#include <iostream>

int main(int argc, char **argv)
{
    std::string line;
    while (std::getline(std::cin, line))
        std::cout << StreetName::spoken(line, argc > 1 ? argv[1] : "hu") << "\n";
}
