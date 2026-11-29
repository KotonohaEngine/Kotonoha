// Synthetic NPS parsing vectors; no proprietary data required.
#include <NitroPak/NpsScript.hpp>

#include <iostream>
#include <stdexcept>
#include <string>

int main() {
  try {
    const std::string source =
        "<BACKGROUND SRC=\"title1\">\n"
        "<WIPE EFFECT=\"fade\" TIME=\"10\">\n"
        "<wait time=\"10\">\n"
        "<MARKER NAME=\"#startselection\">\n"
        "<CHOICE HREF=\"#prologue\" TEXT=\"Prologue\"></A>\n"
        "  A time of war.\n"
        "// comment\n";
    const auto commands = NitroPak::parseNps(source);
    if (commands.size() != 6)
      throw std::runtime_error("NPS: unexpected command count");
    if (commands[0].tag != "background" ||
        commands[0].attributes.at("src") != "title1")
      throw std::runtime_error("NPS: background attributes not parsed");
    if (commands[1].attributes.at("time") != "10")
      throw std::runtime_error("NPS: wipe attributes not parsed");
    if (commands[3].tag != "marker" ||
        commands[3].attributes.at("name") != "#startselection")
      throw std::runtime_error("NPS: marker not parsed");
    if (commands[4].tag != "choice" ||
        commands[4].attributes.at("text") != "Prologue" ||
        commands[4].attributes.at("href") != "#prologue")
      throw std::runtime_error("NPS: choice not parsed");
    if (!commands[5].tag.empty() ||
        commands[5].text.find("war") == std::string::npos)
      throw std::runtime_error("NPS: dialogue text not parsed");
    std::cout << "NPS parser regressions passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "NPS parser regression: " << error.what() << '\n';
    return 1;
  }
}
