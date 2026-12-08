// Synthetic NPS parsing vectors; no proprietary data required.
#include <NitroPak/NpsRuntime.hpp>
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
    // Neutral runtime: markers, variables, dialogue and choice jumps.
    const std::string story =
        "<MARKER NAME=\"#start\">\n"
        "<BACKGROUND SRC=\"title1\">\n"
        "<A HREF=\"#next\" OPERATOR=\"ambitionOP=0;\"></A>\n"
        "  A time of war.\n"
        "<MARKER NAME=\"#next\">\n"
        "<CHOICE HREF=\"#prologue\" TEXT=\"Prologue\"></A>\n"
        "<CHOICE HREF=\"#manual\" TEXT=\"Manual\"></A>\n"
        "<MARKER NAME=\"#prologue\">\n"
        "  The story begins.\n"
        "<MARKER NAME=\"#manual\">\n"
        "  Manual text.\n";
    NitroPak::NpsRuntime runtime;
    runtime.load(NitroPak::parseNps(story));
    auto step = runtime.advance();
    if (step.kind != NitroPak::NpsRuntime::StepKind::Background ||
        step.parameter != "title1")
      throw std::runtime_error("NPS runtime: background step");
    // <A> carries OPERATOR but is not a boundary; advance reaches the text.
    step = runtime.advance();
    if (step.kind != NitroPak::NpsRuntime::StepKind::Text ||
        step.text.find("war") == std::string::npos)
      throw std::runtime_error("NPS runtime: dialogue step");
    if (runtime.variables().at("ambitionOP") != "0")
      throw std::runtime_error("NPS runtime: OPERATOR variable");
    step = runtime.advance();
    if (step.kind != NitroPak::NpsRuntime::StepKind::Choice ||
        runtime.choices().size() != 2)
      throw std::runtime_error("NPS runtime: choice step");
    if (runtime.select(0) != "#prologue")
      throw std::runtime_error("NPS runtime: choice destination");
    step = runtime.advance();
    if (step.kind != NitroPak::NpsRuntime::StepKind::Text ||
        step.text.find("begins") == std::string::npos)
      throw std::runtime_error("NPS runtime: story jump");

    NitroPak::NpsRuntime predictor;
    predictor.load(NitroPak::parseNps(
        "<BACKGROUND SRC=\"opening\">\n"
        "<WAIT TIME=\"30\">\n"
        "<BACKGROUND SRC=\"common\">\n"
        "<CHOICE HREF=\"#left\" TEXT=\"Left\"></A>\n"
        "<CHOICE HREF=\"#right\" TEXT=\"Right\"></A>\n"
        "<MARKER NAME=\"#left\">\n"
        "<BACKGROUND SRC=\"left\">\n"
        "  Left text.\n"
        "<MARKER NAME=\"#right\">\n"
        "<BACKGROUND SRC=\"right\">\n"
        "  Right text.\n"));
    if (predictor.advance().kind !=
        NitroPak::NpsRuntime::StepKind::Background)
      throw std::runtime_error("NPS predictor: opening background");
    if (predictor.nextPredictableBackground() != "common")
      throw std::runtime_error("NPS predictor: linear common background");
    if (predictor.advance().kind != NitroPak::NpsRuntime::StepKind::Wait ||
        predictor.nextPredictableBackground() != "common")
      throw std::runtime_error("NPS predictor: wait boundary");
    if (predictor.advance().kind !=
            NitroPak::NpsRuntime::StepKind::Background ||
        predictor.nextPredictableBackground())
      throw std::runtime_error("NPS predictor: choice must stop speculation");
    if (predictor.advance().kind != NitroPak::NpsRuntime::StepKind::Choice)
      throw std::runtime_error("NPS predictor: expected choice boundary");
    if (predictor.nextPredictableBackground())
      throw std::runtime_error("NPS predictor: pending choice must be opaque");
    if (predictor.select(0) != "#left" ||
        predictor.nextPredictableBackground() != "left")
      throw std::runtime_error("NPS predictor: selected branch background");
    if (predictor.advance().kind !=
            NitroPak::NpsRuntime::StepKind::Background ||
        predictor.nextPredictableBackground())
      throw std::runtime_error("NPS predictor: marker must stop other branch");

    NitroPak::NpsRuntime externalRuntime;
    externalRuntime.load(NitroPak::parseNps(
        "<A HREF=\"map_screen.nps\"></A>\n"));
    const auto externalStep = externalRuntime.advance();
    if (externalStep.kind != NitroPak::NpsRuntime::StepKind::External ||
        externalStep.parameter != "map_screen.nps")
      throw std::runtime_error("NPS runtime: external script boundary");

    NitroPak::NpsRuntime upperRuntime;
    upperRuntime.load(NitroPak::parseNps(
        "<A HREF=\"MAP_SCREEN.NPS\"></A>\n"));
    const auto upperStep = upperRuntime.advance();
    if (upperStep.kind != NitroPak::NpsRuntime::StepKind::External ||
        upperStep.parameter != "MAP_SCREEN.NPS")
      throw std::runtime_error("NPS runtime: uppercase external script");
    if (upperRuntime.nextPredictableBackground())
      throw std::runtime_error("NPS predictor: external script boundary");

    std::cout << "NPS parser regressions passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "NPS parser regression: " << error.what() << '\n';
    return 1;
  }
}
