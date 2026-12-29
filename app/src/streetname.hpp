#ifndef STREETNAME_HPP_
#define STREETNAME_HPP_

#include <string>
#include <vector>

// Turns the street names of a route step into something a speech synthesizer
// reads well. Plain C++98 without Qt (host tests); all strings are UTF-8.
namespace StreetName
{
    // The one name worth saying out of a step's names: a real name before a
    // road number, never a bare E-road or link-road number. "" = say nothing.
    std::string choose(const std::vector<std::string> &names);

    // True for a name that needs the Hungarian voice whatever the app's
    // language is ("... utca", "... út", letters only Hungarian has).
    bool isHungarian(const std::string &name);

    // The name as it should be handed to the synthesizer for lang ("hu" or
    // "en"): abbreviations written out, historic spellings respelled.
    std::string spoken(const std::string &name, const std::string &lang);
}

#endif /* STREETNAME_HPP_ */
