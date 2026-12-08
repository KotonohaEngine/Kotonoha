// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <N2System/ScriptVm.hpp>
#include <iostream>
#include <stdexcept>
#include <string>

static void check(bool value, const char *name) {
  if (!value)
    throw std::runtime_error(name);
}

int main() {
  try {
    // Test VariableStore
    N2System::VariableStore vars;
    vars.setInt("$counter", 10);
    vars.setString("@name", "Okabe");
    vars.setFlag("#flag_start", true);

    check(vars.getInt("$counter") == 10, "VariableStore getInt");
    check(vars.getString("@name") == "Okabe", "VariableStore getString");
    check(vars.getFlag("#flag_start") == true, "VariableStore getFlag");

    check(vars.evaluateInt("$counter + 5") == 15, "Expression evaluateInt +");
    check(vars.evaluateBool("$counter == 10") == true,
          "Expression evaluateBool ==");
    check(vars.evaluateString("@name + ' Rintarou'") == "Okabe Rintarou",
          "Expression evaluateString +");

    check(vars.evaluateInt("20 - 5 - 3") == 12, "left associative subtraction");
    check(vars.evaluateInt("24 / 4 * 2") == 12, "equal precedence multiply/divide");
    check(vars.evaluateInt("2 + 3 * 4") == 14, "operator precedence");
    check(vars.evaluateInt("20 % 6 * 2") == 4, "remainder precedence");
    check(vars.evaluateInt("2 * -3") == -6, "unary minus after operator");
    check(vars.evaluateInt("-(2 + 3)") == -5, "unary minus on group");
    check(vars.evaluateBool("\"start\" == \"start\""), "string comparison");
    check(!vars.evaluateBool("\"start\" == \"end\""), "string inequality");
    check(vars.evaluateString("\"a\" + \"b\"") == "ab", "literal concatenation");
    check(vars.evaluateInt("9223372036854775807 + 1") == 0,
          "overflow is deterministic");

    // Test SceneGraph
    N2System::SceneGraph scene;
    auto *bg = scene.createEntity("bg", N2System::EntityType::Sprite);
    bg->imagePath = "bg01.png";

    auto *ch = scene.createEntity("kurisu", N2System::EntityType::Sprite);
    ch->imagePath = "chr01.png";

    scene.moveEntity("kurisu", 100.0f, 200.0f, 0.0f);
    check(ch->x == 100.0f && ch->y == 200.0f, "SceneGraph moveEntity");

    scene.fadeEntity("kurisu", 0.5f, 0.0f);
    check(ch->opacity == 0.5f, "SceneGraph fadeEntity");

    // Test AudioSystem
    N2System::AudioSystem audio;
    audio.playBgm("bgm01.ogg", true, 0.0f);
    check(audio.bgmChannel().isPlaying, "AudioSystem playBgm");
    check(audio.bgmChannel().assetPath == "bgm01.ogg", "AudioSystem bgm path");

    using N2System::AudioChannelKind;
    audio.playBgm("bgm01.ogg", true, 1000);
    audio.update(0.5f);
    check(audio.bgmChannel().volume == 0.5f, "BGM fade-in starts from silence");
    audio.update(0.5f);
    audio.fadeVolume(AudioChannelKind::Bgm, 0, 1000);
    audio.update(1.0f);
    check(audio.bgmChannel().isPlaying && audio.bgmChannel().volume == 0 &&
          audio.bgmChannel().assetPath == "bgm01.ogg", "mute does not stop music");
    audio.fadeVolume(AudioChannelKind::Bgm, 1, 1000);
    audio.update(0.5f);
    check(audio.bgmChannel().volume == 0.5f, "unmute retains channel");
    audio.stopBgm(500);
    audio.update(0.5f);
    check(!audio.bgmChannel().isPlaying, "explicit stop fades out");
    audio.fadeVolume(AudioChannelKind::Voice, 0.5f, 1000);
    check(!audio.voiceChannel().isPlaying, "volume does not start idle voice");
    audio.fadeVolume(AudioChannelKind::Se, 0.25f, 1000);
    audio.playSe("se.ogg");
    check(audio.seChannels().at(0).volume == 0.25f, "idle SE master volume");

    audio.playVoice("same.ogg");
    const auto firstVoiceId = audio.voiceChannel().playbackId;
    audio.playVoice("same.ogg");
    check(audio.voiceChannel().playbackId > firstVoiceId,
          "identical voice requests have distinct playback identities");
    const auto firstSeId = audio.seChannels().at(0).playbackId;
    audio.playSe("se.ogg", 1);
    check(audio.seChannels().at(1).playbackId > firstSeId,
          "SE request order is deterministic");
    const auto voiceIdBeforeRestore = audio.voiceChannel().playbackId;
    const auto savedBgm = audio.bgmChannel();
    const auto savedVoice = audio.voiceChannel();
    const auto savedSe = audio.seChannels();
    audio.restore(savedBgm, savedVoice, savedSe);
    check(audio.voiceChannel().playbackId > voiceIdBeforeRestore,
          "restored active voice is a new host playback request");

    // Test DialogueSystem
    N2System::DialogueSystem dialogue;
    dialogue.setDialogue("Okabe", "El Psy Kongroo", "voice01.ogg");
    check(dialogue.speaker() == "Okabe", "DialogueSystem speaker");
    check(dialogue.fullText() == "El Psy Kongroo", "DialogueSystem fullText");
    check(!dialogue.backlog().empty(), "DialogueSystem backlog");

    N2System::DialogueSystem unicode;
    const std::string first = u8"\u65e5";
    const std::string text = u8"\u65e5\u672c\u8a9e\U0001f600";
    unicode.setDialogue("System", text);
    unicode.setTypewriterSpeed(2.0f);
    check(unicode.totalCharCount() == 4, "UTF-8 scalar count");
    unicode.update(0.5f);
    check(unicode.visibleText() == first && unicode.isTyping(),
          "UTF-8 first scalar reveal");
    unicode.setTypewriterSpeed(4.0f);
    unicode.update(0.25f);
    check(unicode.visibleText() == u8"\u65e5\u672c",
          "speed change preserves progress");
    N2System::DialogueSystem restored;
    restored.restore("System", text, "", {}, unicode.visibleCharCount(),
                     4.0f, true, false);
    restored.update(0.5f);
    check(restored.visibleText() == text && !restored.isTyping(),
          "UTF-8 restored reveal finishes at scalar count");
    restored.restore("System", text, "", {}, text.size(), 30.0f, false, false);
    check(restored.visibleCharCount() == 4, "legacy full byte count clamps");
    restored.setDialogue("System", std::string("\xf0\x9f", 2));
    check(restored.totalCharCount() == 2, "truncated UTF-8 does not overrun");

    // Test SaveStateCodec
    N2System::SaveData saveData;
    saveData.chapterName = "main";
    saveData.position = 5;
    saveData.integers["$counter"] = 42;
    saveData.strings["@name"] = "Mayuri";

    auto json = N2System::SaveStateCodec::serializeJson(saveData);
    N2System::SaveData loadedJson;
    check(N2System::SaveStateCodec::deserializeJson(json, loadedJson),
          "SaveState deserializeJson");
    check(loadedJson.chapterName == "main", "SaveData chapter match");

    auto bytes = N2System::SaveStateCodec::serializeBinary(saveData);
    N2System::SaveData loadedBin;
    check(N2System::SaveStateCodec::deserializeBinary(bytes, loadedBin),
          "SaveState deserializeBinary");
    check(loadedBin.integers["$counter"] == 42, "SaveData integer match");

    // Test ScriptVm
    const std::string script = "chapter main {\n"
                               "SetVariable(\"$count\", \"1\");\n"
                               "SetDialogue(\"Okabe\", \"Hello World!\");\n"
                               "WaitKey();\n"
                               "CreateSprite(\"bg\", \"bg.png\");\n"
                               "PlayBgm(\"music.ogg\");\n"
                               "Finish();\n"
                               "}\n";

    N2System::ScriptVm vm;
    vm.loadScript(script, "main");
    vm.step(2); // Runs SetVariable and SetDialogue

    check(vm.dialogueSystem().speaker() == "Okabe", "VM Dialogue speaker");
    check(vm.dialogueSystem().fullText() == "Hello World!", "VM Dialogue text");

    vm.step(1); // Runs WaitKey -> pauses
    check(vm.dialogueSystem().isWaitingForKey(), "VM Waiting for key");

    vm.advance(); // User advances
    vm.step(10);  // Finish script

    check(vm.finished(), "VM script finished");

    // Test N2System ScriptIndex
    N2System::ScriptIndex index = N2System::ScriptIndex::Parse(
        "chapter _001 {\n  PlayVoice(\"000104\");\n}\n");
    check(!index.chapters().empty(), "ScriptIndex parsed chapters");

    N2System::ScriptVm vmConverted;
    vmConverted.loadScript(
        "chapter _001 {\n  SetDialogue(\"Saya\", \"Sako...\");\n}\n", "_001");
    vmConverted.step(5);
    check(vmConverted.dialogueSystem().speaker() == "Saya", "N2System speaker");
    check(vmConverted.dialogueSystem().fullText() == "Sako...",
          "N2System text");

    // Native debugger jumps to a ScriptIndex label without replaying earlier
    // expressions or leaving a stale WaitKey block in the dialogue system.
    const std::string labelSource =
        "chapter main {\n"
        "start:\n"
        "  SetDialogue(\"First\", \"Old dialogue\");\n"
        "  WaitKey();\n"
        "next:\n"
        "  SetDialogue(\"Second\", \"New dialogue\");\n"
        "  WaitKey();\n"
        "}\n";
    N2System::ScriptVm debugVm;
    debugVm.loadScript(labelSource, "main");
    debugVm.step(2);
    check(debugVm.dialogueSystem().isWaitingForKey(),
          "Native VM is blocked before debug jump");
    check(!debugVm.debugJumpToLabel("nonexistent") &&
              debugVm.dialogueSystem().isWaitingForKey(),
          "Unknown label does not mutate the VM");
    check(debugVm.debugJumpToLabel("next") &&
              !debugVm.dialogueSystem().isWaitingForKey(),
          "Valid label clears stale dialogue block");
    debugVm.step(1);
    check(debugVm.dialogueSystem().speaker() == "Second" &&
              debugVm.dialogueSystem().fullText() == "New dialogue",
          "Native debug label jump executes selected destination");

    // Source-level `select { case NAME: ... }` blocks behave like the
    // compiled Select/CaseStrategy: unlabelled CreateChoice(entity) becomes a
    // selectable option, choosing it runs only that case, then resumes after
    // the select block.
    const std::string selectSource =
        "chapter main {\n"
        "CreateChoice(\"start\");\n"
        "CreateSprite(\"start/MouseUsual/img\", \"title-start.png\");\n"
        "select {\n"
        "case start:\n"
        "  SetDialogue(\"A\", \"Chosen\");\n"
        "case load:\n"
        "  SetDialogue(\"B\", \"Skipped\");\n"
        "}\n"
        "SetDialogue(\"End\", \"After\");\n"
        "}\n";
    N2System::ScriptVm selectVm;
    selectVm.loadScript(selectSource, "main");
    selectVm.step(1);
    check(selectVm.hasPendingChoice(), "select: CreateChoice registers option");
    check(!selectVm.waitingForChoice(),
          "select: choice registration does not interrupt visual setup");
    selectVm.step(10);
    check(selectVm.waitingForChoice() &&
              selectVm.sceneGraph().findEntity("start/MouseUsual/img"),
          "select: VM yields after building choice visuals");
    const auto options = selectVm.pendingChoiceOptions();
    check(options.size() == 1 && options[0] == "start",
          "select: option label comes from the entity name");
    selectVm.selectChoice(0);
    check(!selectVm.waitingForChoice(),
          "select: selecting an option clears the pending-choice state");
    selectVm.step(10);
    const auto &backlog = selectVm.dialogueSystem().backlog();
    bool chosenSeen = false, skippedSeen = false, afterSeen = false;
    for (const auto &entry : backlog) {
      chosenSeen |= entry.text == "Chosen";
      skippedSeen |= entry.text == "Skipped";
      afterSeen |= entry.text == "After";
    }
    check(chosenSeen && afterSeen && !skippedSeen,
          "select: only the chosen case runs before continuing");

    N2System::ScriptVm nativeMenuVm;
    nativeMenuVm.loadScript(
        "chapter main {\n"
        "CreateChoice(\"start\");\n"
        "CreateSprite(\"start/MouseUsual/img\", \"start.png\");\n"
        "CreateChoice(\"load\");\n"
        "CreateSprite(\"load/MouseUsual/img\", \"load.png\");\n"
        "select {\n"
        "case start:\n"
        "  SetDialogue(\"Menu\", \"Start route\");\n"
        "case load:\n"
        "  SetDialogue(\"Menu\", \"Load route\");\n"
        "}\n"
        "}\n",
        "main");
    nativeMenuVm.step(20);
    const auto nativeMenuOptions = nativeMenuVm.pendingChoiceOptions();
    check(nativeMenuVm.waitingForChoice() &&
              nativeMenuOptions == std::vector<std::string>{"start", "load"},
          "select: exposes every authored choice entity in case order");
    nativeMenuVm.selectChoice(1);
    nativeMenuVm.step(10);
    check(!nativeMenuVm.sceneGraph().findEntity("start") &&
              !nativeMenuVm.sceneGraph().findEntity("load") &&
              !nativeMenuVm.dialogueSystem().backlog().empty() &&
              nativeMenuVm.dialogueSystem().backlog().back().text ==
                  "Load route",
          "select: native entity selection removes menu and jumps to case");

    N2System::ScriptVm splitSelectVm;
    splitSelectVm.loadScript(
        "chapter main {\n"
        "CreateChoice(\"start\");\n"
        "CreateSprite(\"start/MouseUsual/img\", \"start.png\");\n"
        "select\n"
        "{\n"
        "case start:\n"
        "  SetDialogue(\"Menu\", \"Started\");\n"
        "}\n"
        "}\n",
        "main");
    splitSelectVm.step(20);
    check(splitSelectVm.waitingForChoice(),
          "select: separate opening brace registers selection wait");
    check(splitSelectVm.sceneGraph().findEntity("start/MouseUsual/img"),
          "select: separate opening brace yields after visual setup");

    N2System::ScriptVm predictiveVm;
    predictiveVm.loadScript(R"NSS(chapter main {
  WaitKey();
  CreateChoice("trails", "Left", "Right");
  select {
    case Left:
      CreateSprite("background", "image/bg/shared.bmp");
      CreateSprite("marker", "image/fg/left.bmp");
      CreateSprite("variable", @path);
      CreateSprite("computed", "image/" + @suffix);
    case Right:
      LoadImage("background", "image/bg/shared.bmp");
      CreateTexture("marker", "image/fg/right.bmp");
  }
  WaitKey();
})NSS", "main", true);
    predictiveVm.step();
    check(predictiveVm.predictiveImages().empty(),
          "NSS prediction stops at an unopened choice");
    predictiveVm.advance();
    predictiveVm.step();
    const std::string commonImage = "image/bg/shared.bmp";
    check(predictiveVm.predictiveImages() ==
              std::vector<std::string>{commonImage},
          "NSS open choice predicts only its common literal image");
    predictiveVm.selectChoice(0);
    check(predictiveVm.predictiveImages() ==
              std::vector<std::string>{commonImage, "image/fg/left.bmp"},
          "NSS prediction stops at the next case and excludes expressions");
    predictiveVm.step();
    const auto *background = predictiveVm.sceneGraph().findEntity("background");
    check(background && background->imagePath == commonImage,
          "NSS runtime uses the predicted literal path including slashes");

    N2System::ScriptVm unknownCaseVm;
    unknownCaseVm.loadScript(R"NSS(chapter main {
  CreateChoice("trails", "Left", "Unknown");
  select {
    case Left:
      CreateSprite("background", "image/bg/left.bmp");
  }
})NSS", "main", true);
    unknownCaseVm.step();
    check(unknownCaseVm.hasPendingChoice() &&
              unknownCaseVm.predictiveImages().empty(),
          "NSS unknown choice destinations prevent branch speculation");

    // Authored `function NAME() { ... }` blocks are callable chapters, so
    // boot scripts that build their title menu inside ShowTitle() reach the
    // CreateChoice/select path instead of silently no-oping the call.
    const std::string functionSource =
        "function ShowTitle()\n"
        "{\n"
        "  SetDialogue(\"Title\", \"Shown\");\n"
        "  CreateChoice(\"start\");\n"
        "}\n"
        "chapter main {\n"
        "  ShowTitle();\n"
        "}\n";
    N2System::ScriptVm functionVm;
    functionVm.loadScript(functionSource, "main");
    functionVm.step(3);
    check(functionVm.dialogueSystem().fullText() == "Shown",
          "user-defined function body executes");
    check(functionVm.hasPendingChoice(),
          "function body CreateChoice reaches the shared choice path");

    // Retail NSS scripts are loaded permissively: assignments and bare calls
    // stay inert while indexed invocations remain executable.
    const std::string retailLike =
        "chapter main {\n"
        "$SYSTEM_menu_lock = false;\n"
        "CreateChoice(\"start\", \"Start\");\n"
        "}\n";
    N2System::ScriptVm permissiveVm;
    permissiveVm.loadScript(retailLike, "main", true);
    permissiveVm.step(2);
    check(permissiveVm.hasPendingChoice(),
          "permissive retail script still executes indexed calls");

    // Authored title scripts assign a destination variable, then branch on it.
    const std::string flowSource =
        "chapter main {\n"
        "$destination = \"\";\n"
        "if($destination == \"start\") {\n"
        "  SetDialogue(\"System\", \"wrong branch\");\n"
        "} else {\n"
        "  SetDialogue(\"System\", \"menu branch\");\n"
        "}\n"
        "$destination = \"start\";\n"
        "if($destination == \"start\") {\n"
        "  SetDialogue(\"System\", \"gameplay branch\");\n"
        "} else {\n"
        "  SetDialogue(\"System\", \"wrong branch\");\n"
        "}\n"
        "WaitKey();\n"
        "Finish();\n"
        "}\n";
    N2System::ScriptVm flowVm;
    flowVm.loadScript(flowSource, "main");
    flowVm.step(64);
    check(flowVm.dialogueSystem().speaker() == "System" &&
              flowVm.dialogueSystem().fullText() == "gameplay branch",
          "NSS assignments and if/else must select the gameplay branch");
    check(flowVm.variables().getString("$destination") == "start",
          "NSS assignment must update the variable store");

    const std::string loops = R"NSS(chapter main {
$i = 0;
$sum = 0;
while ($i < 6) {
  $i++;
  if ($i == 2) {
    continue;
  } else if ($i == 5) {
    break;
  } else {
    $sum += $i;
  }
}
while ($i < 0) {
  $sum = 999;
}
$destination = "start";
if ($destination == "start") {
  $sum += 10;
} else {
  $sum = 999;
}
Finish();
}
)NSS";
    for (bool permissive : {false, true}) {
      N2System::ScriptVm loopVm;
      loopVm.loadScript(loops, "main", permissive);
      for (int frame = 0; frame < 100; ++frame)
        loopVm.step(3);
      check(loopVm.variables().getInt("$i") == 5, "loop break and increment");
      check(loopVm.variables().getInt("$sum") == 18, "loop continue/else/zero iterations");
      check(loopVm.variables().getString("$destination") == "start",
            "quoted assignment in strict and permissive paths");
    }
    N2System::ScriptVm nestedVm;
    nestedVm.loadScript(R"NSS(chapter main {
$i = 0;
$n = 0;
while ($i < 3) {
  $i++;
  $j = 0;
  while ($j < 2) {
    $j++;
    $n++;
  }
}
Finish();
}
)NSS", "main");
    nestedVm.step(128);
    check(nestedVm.variables().getInt("$n") == 6, "nested loops");

    N2System::ScriptVm endlessVm;
    endlessVm.loadScript(R"NSS(chapter main {
while (true) {
  $n++;
}
}
)NSS", "main");
    check(endlessVm.step(20) == 20, "infinite loop honors cooperative budget");

    // Lexical boundaries are independent of line layout and trivia.
    const std::string formatted = R"NSS(
function helper()
{
  $n += 2; return; $n = 999;
}
scene scene1 { $n += 3; }
chapter main {
  $i = 0; $n = 0;
  while (
      $i < 3
  ) /* comment with { ; } */
  {
    $i++; if ($i == 2) { continue; } // ignored }
    helper (); $n += 1;
  }
  if ($n == 6)
  { Call("scene1"); } else { $n = 999; }
  SetDialogue("System", "literal { ; } // text");
  Finish();
}
)NSS";
    for (bool permissive : {false, true}) {
      N2System::ScriptVm lexicalVm;
      lexicalVm.loadScript(formatted, "main", permissive);
      lexicalVm.step(128);
      check(lexicalVm.variables().getInt("$n") == 9,
            "same-line blocks, multiline condition, scene and bare return");
      check(lexicalVm.dialogueSystem().fullText() == "literal { ; } // text",
            "delimiters and comment marker inside quoted string preserved");
    }
    N2System::ScriptVm quotedVm;
    quotedVm.loadScript(R"NSS(chapter main {
SetDialogue ("A", "say \"hi\"", "");
Finish();
})NSS", "main", true);
    quotedVm.step(8);
    check(quotedVm.dialogueSystem().fullText() == "say \"hi\"" &&
          quotedVm.dialogueSystem().voicePath().empty(),
          "permissive escapes and empty last argument");

    std::cout << "All N2System VM tests passed!\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "ScriptVmTest error: " << e.what() << "\n";
    return 1;
  }
}
