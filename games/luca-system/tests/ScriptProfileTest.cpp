#include <LucaSystem/LucaSystemScript.hpp>
#include <LucaSystem/OpcodeTable.hpp>
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
using Bytes = std::vector<uint8_t>;
using P = LucaSystem::ScriptBranchProfile;
void check(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
void append(Bytes &bytes, uint8_t opcode, const Bytes &raw) {
  const auto len = raw.size() + 4;
  bytes.insert(bytes.end(), {uint8_t(len), uint8_t(len >> 8), opcode, 0});
  bytes.insert(bytes.end(), raw.begin(), raw.end());
  if (len & 1)
    bytes.push_back(0);
}
Bytes addr(uint32_t value) {
  return {uint8_t(value), uint8_t(value >> 8),
          uint8_t(value >> 16), uint8_t(value >> 24)};
}
template <class F> void rejects(F f) {
  try {
    f();
  } catch (const std::runtime_error &) {
    return;
  }
  throw std::runtime_error("expected malformed profile to be rejected");
}
void test() {
  const auto table = LucaSystem::OpcodeTable::parse(
      "MESSAGE\nONGOTO\nGOTO\nLOG_BEGIN\nRETURN\nFARCALL\nIFY\nSELECT\nBATTLE\n");
  for (auto profile : {P::Cartagra, P::LittleBusters, P::Air}) {
    Bytes scenario;
    append(scenario, 0, {1});
    Bytes operand = profile == P::Cartagra ? Bytes{0, 0, 'x', 0, 1, 0}
                   : profile == P::Air ? Bytes{255, 255, 'x', 0, 1, 0}
                   : Bytes{'x', 0};
    const uint32_t target = uint32_t(scenario.size() + 4 + operand.size() + 4);
    const auto address = addr(target);
    operand.insert(operand.end(), address.begin(), address.end());
    append(scenario, 1, operand);
    append(scenario, 4, {});
    std::map<std::string, LucaSystem::Script> scripts;
    scripts.try_emplace("s", "s", scenario);
    const auto result = LucaSystem::PatchProfileRaw(
        scripts, {{"s", {{0, {1, 2, 3}}}}}, table, profile);
    const LucaSystem::Script patched("s", result.at("s"));
    const auto moved = addr(target + 2);
    check(patched.valid() && patched.instructions()[2].pos == target + 2 &&
              std::equal(moved.begin(), moved.end(),
                         patched.instructions()[1].rawBytes.end() - 4),
          "indexed branch relocation");
    rejects([&] { (void)LucaSystem::PatchProfileRaw(
        scripts, {{"s", {{6, {1, 2}}}}}, table, profile); });
  }
  // Typed MESSAGE patches preserve the other language and opaque tail.
  for (const auto profile : {P::Air, P::Cartagra, P::LittleBusters}) {
    Bytes msg{0, 0};
    if (profile == P::Air)
      msg.insert(msg.end(), {1, 0, 'J', 0, 0, 0, 255, 255, 'E', 0,
                             0, 0, 0, 0, 0xab});
    else if (profile == P::Cartagra)
      msg.insert(msg.end(), {1, 0, 'J', 0, 0, 0, 0xab});
    else
      msg.insert(msg.end(), {'J', 0, 0, 0, 'E', 0, 0, 0, 0xab});
    Bytes code;
    append(code, 0, msg);
    append(code, 4, {});
    std::map<std::string, LucaSystem::Script> scripts;
    scripts.try_emplace("s", "s", code);
    const auto result = LucaSystem::PatchProfileText(
        scripts, {{"s", {{0, "long"}}}}, table, profile);
    const LucaSystem::Script patched("s", result.at("s"));
    check(patched.valid() && patched.instructions()[0].rawBytes.back() == 0xab &&
              patched.instructions()[0].len > scripts.at("s").instructions()[0].len,
          "typed MESSAGE grows and preserves opaque trailing bytes");
  }
  {
    Bytes select(8, 0);
    select.insert(select.end(), {'J', 0, 0, 0, 'E', 0, 0, 0, 1, 0, 2, 0, 3, 0});
    Bytes battle{103, 0, 'J', 0, 0, 0, 'E', 0, 0, 0, '#', '1', 0,
                 'K', 0, 0, 0, 'F', 0, 0, 0};
    Bytes code;
    append(code, 7, select);
    append(code, 8, battle);
    const LucaSystem::Script script("s", code);
    const auto &instructions = script.instructions();
    const auto a = LucaSystem::ReadProfileDialogue(instructions[0], table,
                                                     P::LittleBusters);
    const auto b = LucaSystem::ReadProfileDialogue(instructions[1], table,
                                                     P::LittleBusters);
    const auto pairs = LucaSystem::ReadProfileDialogues(
        instructions[1], table, P::LittleBusters);
    check(a && b && a->source == "J" && a->target == "E" &&
              b->source == "J" && b->target == "E" && pairs.size() == 2 &&
              pairs[1].source == "K" && pairs[1].target == "F",
          "SELECT and BATTLE bilingual fields decode");
    const std::map<std::string, LucaSystem::Script> scripts{{"s", script}};
    const auto result = LucaSystem::PatchProfileFields(
        scripts, {{"s", {{0, {{0, "choice"}}},
                         {uint32_t(instructions[1].pos),
                          {{0, "battle"}, {1, "second translation"}}}}}},
        table, P::LittleBusters);
    const LucaSystem::Script patched("s", result.at("s"));
    check(LucaSystem::ReadProfileDialogue(patched.instructions()[0], table,
              P::LittleBusters)->target == "choice" &&
          LucaSystem::ReadProfileDialogue(patched.instructions()[1], table,
              P::LittleBusters)->target == "battle" &&
          LucaSystem::ReadProfileDialogues(patched.instructions()[1], table,
              P::LittleBusters)[1].target == "second translation" &&
          patched.instructions()[1].rawBytes.back() == 0,
          "SELECT/BATTLE multi-field typed round trip");
  }
  {
    // Real scripts may have two fixed uint16s before the dialogue
    // or a single fixed uint16 before a GOTO address.
    Bytes code;
    append(code, 0, {0x11, 0x22, 0x33, 0x44, 0, 0, 1, 0, 'J', 0, 0, 0,
                     255, 255, 'E', 0, 0, 0, 0, 0});
    code[3] = 2;
    const size_t jump = code.size();
    const auto target = uint32_t(jump + 10);
    Bytes operand{0x55, 0x66};
    const auto address = addr(target);
    operand.insert(operand.end(), address.begin(), address.end());
    append(code, 2, operand);
    code[jump + 3] = 1;
    append(code, 4, {});
    const std::map<std::string, LucaSystem::Script> scripts{
        {"s", LucaSystem::Script("s", code)}};
    const auto text = LucaSystem::ReadProfileDialogue(
        scripts.at("s").instructions()[0], table, P::Air);
    check(text && text->source == "J" && text->target == "E",
          "Dialogue decoder skips fixed operands");
    const auto edits = LucaSystem::PatchProfileText(
        scripts, {{"s", {{0, "long"}}}}, table, P::Air);
    const LucaSystem::Script patched("s", edits.at("s"));
    const auto &ops = patched.instructions();
    const auto moved = addr(uint32_t(ops[2].pos));
    check(ops[0].fixedParam == Bytes({0x11, 0x22, 0x33, 0x44}) &&
          ops[1].fixedParam == Bytes({0x55, 0x66}) &&
          std::equal(moved.begin(), moved.end(), ops[1].paramBytes.begin()),
          "Relocation retains fixed words and updates only branch address");
  }
  Bytes a, b;
  append(a, 0, {1});
  append(a, 4, {});
  Bytes call{3, 0, 'a', 0, 6, 0, 0, 0, 0x99};
  append(b, 5, call);
  std::map<std::string, LucaSystem::Script> scripts;
  scripts.try_emplace("a", "a", a);
  scripts.try_emplace("b", "b", b);
  const auto result = LucaSystem::PatchProfileRaw(
      scripts, {{"a", {{0, {1, 2, 3}}}}}, table, P::LittleBusters);
  const LucaSystem::Script patched("b", result.at("b"));
  check(patched.valid() && patched.instructions()[0].rawBytes[4] == 8 &&
            patched.instructions()[0].rawBytes.back() == 0x99,
        "incoming FARCALL relocates and opaque operand survives");
  Bytes bad;
  append(bad, 6, {});
  scripts.insert_or_assign("b", LucaSystem::Script("b", bad));
  rejects([&] { (void)LucaSystem::PatchProfileRaw(
      scripts, {}, table, P::Cartagra); });
}
}
int main() {
  try {
    test();
    std::cout << "LucaSystem profile relocation PASS\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
