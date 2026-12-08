// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <N2System/NsbScript.hpp>
#include <N2System/NsxModule.hpp>
#include <N2System/NsxVm.hpp>
#include <N2System/NsxWriter.hpp>
#include <N2System/NsxGlobals.hpp>
#include <N2System/NsxCompiler.hpp>
#include <N2System/NsxGameHost.hpp>
#include <N2System/NsbVm.hpp>
#include <N2System/DialogueMarkup.hpp>
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;

void require(bool cond, const char *msg) {
  if (!cond)
    throw std::runtime_error(msg);
}

void put16(Bytes &b, std::uint16_t v) {
  b.push_back(static_cast<std::uint8_t>(v & 0xFF));
  b.push_back(static_cast<std::uint8_t>(v >> 8));
}

void put32(Bytes &b, std::uint32_t v) {
  for (int i = 0; i < 4; ++i)
    b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

Bytes utf16(std::string_view ascii) {
  Bytes out;
  for (unsigned char c : ascii) {
    out.push_back(c);
    out.push_back(0);
  }
  return out;
}

void addInsn(Bytes &nsb, std::uint32_t line, std::uint16_t op,
             const std::vector<std::string> &args) {
  put32(nsb, line);
  put16(nsb, op);
  put16(nsb, static_cast<std::uint16_t>(args.size()));
  for (const auto &a : args) {
    const auto u = utf16(a);
    put32(nsb, static_cast<std::uint32_t>(u.size()));
    nsb.insert(nsb.end(), u.begin(), u.end());
  }
}

void addMap(Bytes &map, std::uint32_t off, std::string_view name) {
  const auto u = utf16(name);
  put32(map, off);
  put16(map, static_cast<std::uint16_t>(u.size()));
  map.insert(map.end(), u.begin(), u.end());
}
} // namespace

int main() {
  // 1. Test UTF-16LE system.ini parsing
  {
    const std::string iniText =
        "[product]\r\nname=STEINS;GATE\r\nstart=nss/0_boot.nss\r\n"
        "bgm_volume = 600\r\nwidth=800\r\nheight=600\r\n";
    Bytes raw = {0xFF, 0xFE};
    auto u = utf16(iniText);
    raw.insert(raw.end(), u.begin(), u.end());
    auto cfg = N2System::SystemIniConfig::parseUtf16Le(raw);
    require(cfg.productName == "STEINS;GATE", "productName mismatch");
    require(cfg.startScript == "nss/0_boot.nss", "startScript mismatch");
    require(cfg.bgmVolume == 600, "bgmVolume mismatch");
    require(cfg.width == 800 && cfg.height == 600,
            "system.ini viewport dimensions mismatch");
  }

  // 2. Test <PRE> XML block parsing
  {
    auto blk = N2System::NsbVm::parsePreBlock(
        "text00010", "@box00",
        "<PRE @box00>[text00010]\n<voice name=\"Rintaro\" class=\"VID_OKA\" "
        "src=\"voice/OKA_0102\" mode=\"on\">\n\"El Psy "
        "Kongroo.\"<br>Done.</PRE>");
    require(blk.speaker == "Rintaro", "speaker mismatch");
    require(blk.voicePath == "voice/OKA_0102.ogg", "voicePath mismatch");
    require(blk.text == "\"El Psy Kongroo.\"\nDone.", "pre text mismatch");
  }

  // Structured markup preserves style/annotation ranges and command positions.
  {
    const auto doc = N2System::parseDialogueMarkup(
        R"MARK(<FONT size="24" incolor="#ff0000"><i>A</i><RUBY text="reading">B</RUBY></FONT><br><voice NAME = "Speaker" src="a>b" mode="on"><k><SPAN value=12>C</SPAN><PRE><literal></PRE>)MARK");
    require(doc.text == "AB\nC<literal>", "markup flattened text");
    require(doc.ranges.size() == 4, "markup range count");
    require(doc.ranges[0].kind == "font" && doc.ranges[0].begin == 0 &&
            doc.ranges[0].end == 2, "font range");
    require(doc.ranges[2].kind == "ruby" &&
            doc.ranges[2].attributes.at("text") == "reading", "ruby annotation");
    require(doc.commands.size() == 2 && doc.commands[0].offset == 3 &&
            doc.commands[0].attributes.at("src") == "a>b", "quoted attribute and voice offset");
    require(doc.commands[1].kind == "k", "halt command");
    require(doc.diagnostics.empty(), "valid markup diagnostic");
    const auto malformed = N2System::parseDialogueMarkup("<FONT size=22>A<unknown>B");
    require(malformed.text == "AB" && malformed.diagnostics.size() == 2,
            "malformed markup recovery");
    const auto stopped = N2System::NsbVm::parsePreBlock("text1", "@box",
        "<PRE @box>[text1]\n<voice name='A' src='clip.OGG'><voice name='A' src='clip.OGG' mode='off'>Done</PRE>");
    require(stopped.voicePath.empty() && stopped.text == "Done", "voice off");
  }

  // Native system UI builtins (NSB magic table + NitroSharp dispatcher).
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    std::uint32_t line = 0;
    auto emit = [&](std::uint16_t op, std::vector<std::string> args) {
      addInsn(nsb, ++line, op, args);
    };
    emit(0x094, {"chapter.main"});
    emit(0x0d1, {"$mx"});
    emit(0x0d1, {"$my"});
    emit(0x054, {"$mx", "$my"});
    emit(0x08e, {});
    emit(0x0d0, {"STRING", "slider"});
    emit(0x0d1, {"$ex"});
    emit(0x0d1, {"$ey"});
    emit(0x053, {"slider", "$ex", "$ey"});
    emit(0x08e, {});
    emit(0x0d0, {"STRING", "slider"});
    emit(0x0d0, {"INT", "75"});
    emit(0x08a, {"slider", "75"});
    emit(0x08e, {});
    emit(0x0d0, {"STRING", "slider"});
    emit(0x06b, {"slider"});
    emit(0x0b0, {"$value"});
    emit(0x08e, {});
    emit(0x04a, {});
    emit(0x0d0, {"STRING", "New history"});
    emit(0x049, {"New history"});
    emit(0x08e, {});
    emit(0x066, {});
    emit(0x0b0, {"$historyEnabled"});
    emit(0x08e, {});
    emit(0x0d4, {"chapter.main"});
    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &out, Bytes &symbols) {
      out = nsb; symbols = map; return true;
    });
    require(vm.boot("nss/0_boot.nss"), "native UI builtin boot");
    vm.setMousePosition(123, 456);
    auto *slider = vm.sceneGraph().createEntity("slider", N2System::EntityType::ScrollBar);
    slider->x = 12; slider->y = 34;
    vm.dialogueSystem().setDialogue("Speaker", "Old history");
    vm.step(1024);
    require(vm.findVar("$mx") && vm.findVar("$mx")->asInt() == 123 &&
            vm.findVar("$my") && vm.findVar("$my")->asInt() == 456,
            "cursor returns both coordinates by reference");
    require(vm.findVar("$ex") && vm.findVar("$ex")->asInt() == 12 &&
            vm.findVar("$ey") && vm.findVar("$ey")->asInt() == 34,
            "entity position returns both coordinates by reference");
    require(vm.findVar("$value") && vm.findVar("$value")->asInt() == 75,
            "scrollbar value round-trip");
    require(vm.dialogueSystem().backlog().size() == 1 &&
            vm.dialogueSystem().backlog().front().text == "New history",
            "clear and append native backlog");
    require(vm.findVar("$historyEnabled") &&
            vm.findVar("$historyEnabled")->asInt() == 1, "enable backlog result");
  }

  // Numeric values in bytecode retain fractional operands and avoid UB.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    std::uint32_t line = 0;
    auto emit = [&](std::uint16_t op, std::vector<std::string> args) {
      addInsn(nsb, ++line, op, args);
    };
    auto literal = [&](const std::string &type, const std::string &value) {
      emit(0x0d0, {type, value});
    };
    auto save = [&](const std::string &name) {
      emit(0x0b0, {name}); emit(0x08e, {});
    };
    emit(0x094, {"chapter.main"});
    literal("FLOAT", "3.5"); literal("FLOAT", "0.5");
    emit(0x0a8, {}); save("$quotient");
    literal("FLOAT", "5.5"); literal("FLOAT", "2.0");
    emit(0x0a9, {}); save("$remainder");
    literal("FLOAT", "1.25"); literal("FLOAT", "1.75");
    emit(0x0c0, {}); save("$equal");
    literal("FLOAT", "1.25"); literal("FLOAT", "1.75");
    emit(0x0c1, {}); save("$unequal");
    literal("FLOAT", "1.5"); save("$compound");
    literal("FLOAT", "0.25"); emit(0x0b1, {"$compound"}); emit(0x08e, {});
    literal("INT", "-9223372036854775808"); literal("INT", "-1");
    emit(0x0a8, {}); save("$overflowDiv");
    literal("INT", "9223372036854775807"); literal("INT", "1");
    emit(0x0a5, {}); save("$overflowAdd");
    literal("INT", "-4"); literal("INT", "1");
    emit(0x0af, {}); save("$shift");
    emit(0x0d4, {"chapter.main"});
    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &out, Bytes &symbols) {
      out = nsb; symbols = map; return true;
    });
    require(vm.boot("nss/0_boot.nss"), "numeric builtin boot");
    vm.step(1024);
    require(vm.findVar("$quotient") && vm.findVar("$quotient")->asFloat() == 7.0,
            "fractional division");
    require(vm.findVar("$remainder") && vm.findVar("$remainder")->asFloat() == 1.5,
            "fractional remainder");
    require(vm.findVar("$equal") && vm.findVar("$equal")->asInt() == 0 &&
            vm.findVar("$unequal") && vm.findVar("$unequal")->asInt() == 1,
            "numeric equality does not truncate fractional values");
    require(vm.findVar("$compound") && vm.findVar("$compound")->asFloat() == 1.75,
            "fractional compound assignment");
    require(vm.findVar("$overflowDiv") && vm.findVar("$overflowDiv")->asInt() == 0 &&
            vm.findVar("$overflowAdd") && vm.findVar("$overflowAdd")->asInt() == 0,
            "integer overflow returns deterministic zero");
    require(vm.findVar("$shift") && vm.findVar("$shift")->asInt() == -2,
            "arithmetic right shift");
    require(N2System::NsbValue::makeFloat(1e100).asInt() == 0,
            "out-of-range float conversion is safe");
  }

  // Unsupported operations and active movie lifetime.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    std::uint32_t line = 0;
    auto emit = [&](std::uint16_t op, std::vector<std::string> args) {
      addInsn(nsb, ++line, op, args);
    };
    auto literal = [&](const std::string &value) {
      emit(0x0d0, {"STRING", value});
    };
    emit(0x094, {"chapter.main"});
    emit(0x044, {}); emit(0x044, {});
    literal("movie"); literal("Play");
    emit(0x023, {"movie", "Play"}); emit(0x08e, {});
    literal("other");
    emit(0x041, {"other"}); emit(0x08e, {});
    literal("movie"); literal("Stop");
    emit(0x023, {"movie", "Stop"}); emit(0x08e, {});
    literal("movie"); literal("Play");
    emit(0x023, {"movie", "Play"}); emit(0x08e, {});
    literal("movie");
    emit(0x024, {"movie"}); emit(0x08e, {});
    emit(0x0d4, {"chapter.main"});
    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &out, Bytes &symbols) {
      out = nsb; symbols = map; return true;
    });
    require(vm.boot("nss/0_boot.nss"), "diagnostics fixture boot");
    auto *movie = vm.sceneGraph().createEntity("movie", N2System::EntityType::Movie);
    movie->moviePath = "movie.ngs";
    vm.step(1024);
    require(vm.finished(), "unrelated WaitPlay must not block movie lifecycle");
    require(!vm.activeMovie().active && !vm.sceneGraph().findEntity("movie"),
            "delete releases active movie");
    const auto &miss = vm.unsupportedOpcodes().at(0x044);
    require(miss.hits == 2 && miss.line == 2 && !miss.module.empty(),
            "unsupported opcode count and first location");
    require(vm.boot("nss/0_boot.nss") && vm.unsupportedOpcodes().empty(),
            "fresh boot clears diagnostics");
  }

  // Retail SELECT_PhID (opcode 0xFA) suspends until a registered phone
  // contact is selected and returns that ID through SW_PHONE_ADRCURCNO.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    std::uint32_t line = 0;
    auto emit = [&](std::uint16_t op, std::vector<std::string> args) {
      addInsn(nsb, ++line, op, args);
    };
    auto literal = [&](const std::string &value) {
      emit(0x0d0, {"STRING", value});
    };
    emit(0x094, {"chapter.main"});
    literal("contact_b");
    emit(0x0f8, {"contact_b"});
    emit(0x08e, {});
    literal("contact_a");
    emit(0x0f8, {"contact_a"});
    emit(0x08e, {});
    emit(0x0fa, {});
    emit(0x08e, {});
    emit(0x0d1, {"$SW_PHONE_ADRCURCNO"});
    emit(0x0b0, {"$selectedContact"});
    emit(0x08e, {});
    emit(0x0d4, {"chapter.main"});

    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &out, Bytes &symbols) {
      out = nsb;
      symbols = map;
      return true;
    });
    require(vm.boot("nss/0_boot.nss"), "phone contact picker boot");
    vm.step(1024);
    require(vm.addressBookPickerActive() &&
                vm.addressBookPickerEntries().size() == 2 &&
                vm.addressBookPickerEntries().front() == "contact_a",
            "0xFA opens a sorted picker for registered phone contacts");
    const auto pendingSelection = vm.saveState();
    N2System::NsbVm restored;
    restored.setLoader([&](std::string_view, Bytes &out, Bytes &symbols) {
      out = nsb;
      symbols = map;
      return true;
    });
    require(restored.loadState(pendingSelection),
            "phone picker snapshot restores its pending interaction");
    require(restored.addressBookPickerActive() &&
                restored.addressBookPickerEntries().size() == 2,
            "phone picker snapshot preserves contact list");
    const auto executedWhileOpen = restored.totalExecuted();
    restored.step(1024);
    require(restored.totalExecuted() == executedWhileOpen,
            "0xFA must suspend its script thread while awaiting selection");
    require(restored.moveAddressBookSelection(1) &&
                restored.addressBookPickerIndex() == 1,
            "phone picker directional input moves the selected contact");
    require(restored.confirmAddressBookSelection(),
            "phone picker confirms the selected contact");
    restored.step(1024);
    require(!restored.addressBookPickerActive() && restored.finished() &&
                restored.findVar("$selectedContact") &&
                restored.findVar("$selectedContact")->asString() == "contact_b",
            "0xFA returns the confirmed ID and resumes script execution");
  }

  // The retail phone-call help image accepts P when phone operations are
  // unlocked; that action sets the script's call-execution flag.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    std::uint32_t line = 0;
    addInsn(nsb, ++line, 0x094, {"chapter.main"});
    addInsn(nsb, ++line, 0x0e4, {});
    addInsn(nsb, ++line, 0x0d4, {"chapter.main"});

    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &out, Bytes &symbols) {
      out = nsb;
      symbols = map;
      return true;
    });
    require(!vm.requestPhoneCall(),
            "P must not request a call before PhoneInit");
    require(vm.boot("nss/0_boot.nss"), "phone call input fixture boot");
    vm.step(16);
    require(vm.phoneState().initialized,
            "phone call input fixture executes PhoneInit");
    vm.setVar("$LF_Phone_Lock", N2System::NsbValue::makeInt(1));
    require(!vm.requestPhoneCall(),
            "P must not bypass the retail phone-operation lock");
    vm.setVar("$LF_Phone_Lock", N2System::NsbValue::makeInt(0));
    require(vm.requestPhoneCall() && vm.findVar("$SF_PhoneCallExec") &&
                vm.findVar("$SF_PhoneCallExec")->asInt() == 1,
            "unlocked phone input sets the retail call-execution flag");
  }

  // Retail PhoneSetMailViewInfo2 (opcode 0xE7) synchronizes the VM's
  // second mail-view line count and tracks the completed-send-mail mode.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    std::uint32_t line = 0;
    auto emit = [&](std::uint16_t op, std::vector<std::string> args) {
      addInsn(nsb, ++line, op, args);
    };
    emit(0x094, {"chapter.main"});
    emit(0x0e7, {});
    emit(0x0d4, {"chapter.main"});

    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &out, Bytes &symbols) {
      out = nsb;
      symbols = map;
      return true;
    });
    require(vm.boot("nss/0_boot.nss"), "0xE7 phone mail fixture boot");
    vm.setVar("$SW_PHONE_SENDMAILNO", N2System::NsbValue::makeInt(0));
    vm.setPhoneMailViewInfo2(4);
    vm.setVar("$SW_PHONE_MODE",
              N2System::NsbValue::makeString("PhoneMode_CompleteSendMail"));
    vm.step(16);
    require(vm.findVar("$SW_PHONE_MAILMAXLINE2") &&
                vm.findVar("$SW_PHONE_MAILMAXLINE2")->asInt() == 4,
            "0xE7 synchronizes mail view line count into the script variable");
    require(vm.phoneState().mailEditComplete &&
                vm.unsupportedOpcodes().count(0x0e7) == 0,
            "0xE7 tracks completed send-mail mode as a supported opcode");

    const auto snapshot = vm.saveState();
    N2System::NsbVm restored;
    restored.setLoader([&](std::string_view, Bytes &out, Bytes &symbols) {
      out = nsb;
      symbols = map;
      return true;
    });
    require(restored.loadState(snapshot), "0xE7 state snapshot restore");
    require(restored.phoneState().mailViewInfo2LineCount == 4 &&
                restored.phoneState().mailEditComplete,
            "0xE7 mail-view state survives snapshots");
  }

  // The retail SendMailEdit_NEXT bytecode advances its pending "<id>_0"
  // sentinel to LR_TARGET_MAILNO before testing whether the mail edit is done.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    std::uint32_t line = 0;
    auto emit = [&](std::uint16_t op, std::vector<std::string> args) {
      addInsn(nsb, ++line, op, args);
    };
    auto setString = [&](const std::string &name, const std::string &value) {
      emit(0x0d0, {"STRING", value});
      emit(0x0b0, {name});
      emit(0x08e, {});
    };
    emit(0x094, {"chapter.main"});
    setString("$SW_PHONE_SENDMAILNO", "FM_To_DAR0001_0");
    setString("$LR_TARGET_MAILNO", "FM_To_DAR0001");
    emit(0x0d1, {"$SW_PHONE_SENDMAILNO"});
    emit(0x0be, {});
    emit(0x08e, {});
    emit(0x0d4, {"chapter.main"});

    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &out, Bytes &symbols) {
      out = nsb;
      symbols = map;
      return true;
    });
    require(vm.boot("nss/0_boot.nss"), "phone mail ID normalization boot");
    vm.step(32);
    const auto *sendMailNo = vm.findVar("$SW_PHONE_SENDMAILNO");
    require(sendMailNo && sendMailNo->kind == N2System::NsbValue::Kind::String &&
                sendMailNo->asString() == "FM_To_DAR0001",
            "post-increment must normalize the retail _0 mail sentinel");
  }

  // Distinct animation wait conditions and deadlines survive snapshots.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    std::uint32_t line = 0;
    auto emit = [&](std::uint16_t op, std::vector<std::string> args) {
      addInsn(nsb, ++line, op, args);
    };
    auto literal = [&](const std::string &type, const std::string &value) {
      emit(0x0d0, {type, value});
    };
    auto mark = [&](const std::string &name) {
      literal("INT", "1"); emit(0x0b0, {name}); emit(0x08e, {});
    };
    emit(0x094, {"chapter.main"});
    literal("STRING", "sprite"); emit(0x03b, {"sprite"}); emit(0x08e, {});
    mark("$moved");
    literal("STRING", "sprite"); literal("INT", "250");
    emit(0x040, {"sprite", "250"}); emit(0x08e, {});
    mark("$timedOut");
    emit(0x0d4, {"chapter.main"});
    auto loader = [&](std::string_view, Bytes &out, Bytes &symbols) {
      out = nsb; symbols = map; return true;
    };
    N2System::NsbVm vm;
    vm.setLoader(loader);
    require(vm.boot("nss/0_boot.nss"), "animation waits boot");
    vm.sceneGraph().createEntity("sprite", N2System::EntityType::Sprite);
    vm.sceneGraph().moveEntity("sprite", 100, 0, 500);
    vm.sceneGraph().fadeEntity("sprite", 0, 2000);
    vm.step(1024);
    require(!vm.findVar("$moved"), "WaitMove blocks while moving");
    vm.update(0.5f); vm.step(1024);
    require(vm.findVar("$moved") && !vm.findVar("$timedOut"),
            "WaitMove ignores unrelated fade; WaitAction still blocks");
    vm.update(0.125f);
    auto saved = vm.saveState();
    N2System::NsbVm restored;
    restored.setLoader(loader);
    require(restored.boot("nss/0_boot.nss") && restored.loadState(saved),
            "animation deadline snapshot restored");
    restored.update(0.125f); restored.step(1024);
    require(restored.findVar("$timedOut") && restored.finished(),
            "WaitAction deadline resumes script before fade completes");
    require(restored.sceneGraph().findEntity("sprite")->isFading,
            "timed-out wait does not cancel animation");
  }

  // NSX container fixture follows the NitroSharp rebuild compiler's layout.
  // No proprietary script or game data is needed to exercise the decoder.
  {
    auto str = [](Bytes &out, const std::string &s) {
      put16(out, static_cast<uint16_t>(s.size()));
      out.insert(out.end(), s.begin(), s.end());
    };
    Bytes file{'N','S','X',0};
    put32(file, 123); put32(file, 0);
    file.resize(40);
    auto patch32 = [&](std::size_t p, uint32_t n) {
      for (unsigned j=0;j<4;++j) file[p+j]=static_cast<uint8_t>(n>>(8*j));
    };
    auto section = [&](unsigned i, const char *name, Bytes data) {
      patch32(12+4*i, static_cast<uint32_t>(file.size()));
      file.insert(file.end(), name, name+3); file.push_back(0);
      put32(file, static_cast<uint32_t>(data.size()+4));
      file.insert(file.end(), data.begin(), data.end());
      put32(file, 0xffffffffu);
    };
    Bytes sub; put16(sub,2); put32(sub,0); put32(sub,18);
    section(0,"SUB",sub);
    Bytes rti, info;
    put16(rti,0);
    info.push_back(0); str(info,"main"); put16(info,1);
    str(info,"@box"); str(info,"line");
    put16(rti,static_cast<uint16_t>(info.size()));
    info.push_back(2); str(info,"helper"); put16(info,0);
    info.push_back(1); str(info,"arg");
    rti.insert(rti.end(),info.begin(),info.end());
    section(1,"RTI",rti);
    Bytes imp; put16(imp,1); str(imp,"common"); section(2,"IMP",imp);
    Bytes strings; put16(strings,2); put32(strings,0); put32(strings,7);
    section(3,"STR",strings);
    Bytes debug; put16(debug,1); put32(debug,10); put32(debug,20);
    put32(debug,6); put32(debug,3); section(4,"DBG",debug);
    patch32(32,static_cast<uint32_t>(file.size()));
    // Main: length 16, one dialogue offset, 4 executable bytes, 8 dialogue bytes.
    put16(file,16); put16(file,1); put16(file,4);
    file.insert(file.end(),{0x50,0,0,0x38});
    // 3 dialogue parts: markup token, blank line, empty code block.
    file.insert(file.end(),{3,0,0,0,1,2,0,0});
    // Include the dialogue Return byte, adjusting main record and second offset.
    file.push_back(0x38);
    // Correct sizes for the 9-byte dialogue record.
    const std::size_t codeStart = file.size()-19;
    file[codeStart]=17;
    // Locate second SUB entry (40 + 8 header + 2 count + 4 first offset).
    patch32(54,19);
    put16(file,3); put16(file,0); file.push_back(0x38);
    put32(file,0xffffffffu);
    patch32(36,static_cast<uint32_t>(file.size()));
    str(file,"Hello"); str(file,"world");

    std::string error;
    auto parsed = N2System::NsxModule::parse(file,"fixture",error);
    require(parsed && error.empty(), "NSX fixture parses");
    require(N2System::serializeNsx(*parsed) == file, "NSX canonical wire round-trip");
    require(parsed->sourceModificationTime == 123 &&
            parsed->imports.size() == 1 && parsed->imports[0] == "common",
            "NSX timestamp and imports");
    require(parsed->getString(1) && *parsed->getString(1) == "world" &&
            !parsed->getString(2), "NSX string tokens");
    const auto *main = parsed->findSubroutine("main");
    const auto *helper = parsed->findSubroutine("helper");
    require(main && main->code.size() == 4 && main->dialogue.size() == 1 &&
            main->dialogue[0].parts.size() == 3 &&
            main->dialogue[0].parts[0].stringToken == 0 &&
            helper && helper->parameters.size() == 1 &&
            helper->parameters[0] == "arg",
            "NSX subroutine and dialogue metadata");
    require(parsed->sourceAt(7) && parsed->sourceAt(7)->sourceStart == 10 &&
            !parsed->sourceAt(9), "NSX source mapping");
    for (std::size_t n = 0; n < file.size(); ++n) {
      Bytes truncated(file.begin(),file.begin()+n);
      require(!N2System::NsxModule::parse(truncated,"bad",error) && !error.empty(),
              "NSX truncated file rejected");
    }
    auto corrupt=file; corrupt[0]='X';
    require(!N2System::NsxModule::parse(corrupt,"bad",error), "NSX bad magic rejected");
    corrupt=file; corrupt[12]=0;
    require(!N2System::NsxModule::parse(corrupt,"bad",error), "NSX bad offset rejected");
    corrupt=file; corrupt[codeStart+12]=9;
    require(!N2System::NsxModule::parse(corrupt,"bad",error), "NSX bad markup token rejected");
  }

  // Global slot lookup is a separate wire file shared across modules.
  {
    N2System::NsxGlobals globals;
    require(globals.ensure("SYSTEM_test") == 0 &&
            globals.ensure("other") == 1 &&
            globals.ensure("SYSTEM_test",true) == 0,
            "NSX variables and flags have independent token spaces");
    const auto bytes=globals.encode();
    std::string error;
    auto parsed=N2System::NsxGlobals::parse(bytes,error);
    require(parsed && parsed->encode()==bytes &&
            parsed->find("other")==1 &&
            parsed->systemVariables==std::vector<uint16_t>{0} &&
            parsed->systemFlags==std::vector<uint16_t>{0},
            "NSX globals wire round-trip");
    for (std::size_t n=0;n<bytes.size();++n) {
      Bytes cut(bytes.begin(),bytes.begin()+n);
      require(!N2System::NsxGlobals::parse(cut,error),"truncated globals rejected");
    }
  }

  // NSS source -> typed NSX compiler -> serialized module -> NSX execution.
  {
    N2System::NsxGlobals globals;
    std::string error;
    const auto source=R"NSS(
function helper($arg) { $sum += $arg; return; $sum = 999; }
chapter main {
  $sum=0; $i=0;
  while ($i < 5) {
    $i++;
    if ($i == 2) continue;
    else if ($i == 4) break;
    helper($i);
  }
  #done = true;
  $fraction = 3.5 / 0.5;
  $msg = "value" + "!";
  select { case start: { $sum += 10; } }
  return;
}
)NSS";
    auto module=N2System::compileNsx(source,"compiled",globals,error);
    require(module && error.empty(),"compile NSS grammar to NSX");
    auto bytes=N2System::serializeNsx(*module);
    auto decoded=N2System::NsxModule::parse(bytes,"compiled",error);
    require(decoded && !decoded->sourceMappings.empty(),"serialized compiler module");
    N2System::NsxVm vm;
    vm.setChoiceQuery([](std::string_view choice){return choice=="start";});
    require(vm.boot(std::make_shared<N2System::NsxModule>(std::move(*decoded)),"main"),
            "boot compiler output");
    vm.run(1000);
    require(vm.state()==N2System::NsxRunState::Yielded,"compiled select yields");
    vm.run(1000);
    require(vm.state()==N2System::NsxRunState::Finished &&
            vm.getSlot(*globals.find("sum")).number==14 &&
            vm.getSlot(*globals.find("i")).number==4 &&
            vm.getSlot(*globals.find("done",true),true).asBool()==true &&
            vm.getSlot(*globals.find("fraction")).number==7 &&
            vm.getSlot(*globals.find("msg")).text=="value!",
            "compiled loops, function parameters, flags, arithmetic and select");
    const auto before=globals.encode();
    require(!N2System::compileNsx("chapter main { $new=1; missing(); }","bad",globals,error) &&
            !error.empty() && globals.encode()==before,"compiler rejects unresolved calls atomically");
  }

  // Compile real builtin calls and run them against the shared scene graph.
  {
    N2System::NsxGlobals globals;
    std::string error;
    auto module=N2System::compileNsx(R"NSS(
chapter main {
  CreateColor("panel",1,0,0,100,50,Red);
  Move("panel",1000,200,100,0,1);
  Position("panel",$x,$y);
  SetTone("panel",Monochrome);
  SetShade("panel",Heavy);
  WaitKey();
  CreateChoice("start");
  select { case start: { Delete("panel"); } }
  Exit();
}
)NSS","host",globals,error);
    require(module.has_value(),"compile NSX game builtins");
    N2System::NsxGameHost host;
    require(host.boot(std::make_shared<N2System::NsxModule>(std::move(*module)),"main"),"boot NSX game host");
    host.run();
    require(host.vm().state()==N2System::NsxRunState::Yielded &&
            host.sceneGraph().findEntity("panel")->isMoving,"NSX move yields");
    host.update(.5f);
    require(host.run()==0 && host.sceneGraph().findEntity("panel")->x==100,"NSX wait holds midpoint");
    host.update(.5f); host.run();
    require(host.vm().getSlot(*globals.find("x")).number==200 &&
            host.vm().getSlot(*globals.find("y")).number==100 &&
            host.sceneGraph().findEntity("panel")->monochrome &&
            host.sceneGraph().findEntity("panel")->boxBlurPasses==16,
            "NSX position outputs and effects");
    require(host.run()==0 && host.advance(),"NSX input wait");
    host.run();
    require(host.choices().size()==1 && host.select(0),"NSX choice exposed");
    for(int i=0;i<4 && host.vm().state()!=N2System::NsxRunState::Finished;++i) host.run();
    require(host.vm().state()==N2System::NsxRunState::Finished &&
            !host.sceneGraph().findEntity("panel"),"NSX selected branch and exit");
  }

  // Execute the native NSX stack instruction stream, not translated NSB.
  {
    auto module = std::make_shared<N2System::NsxModule>();
    module->name = "test";
    module->strings = {"choice"};
    module->imports = {"external"};
    N2System::NsxSubroutine main;
    main.name = "main";
    // LHS is pushed after RHS in the NSX compiler: 1 - 0 = 1.
    main.code = {0x10,0x11,0x22,4,0x19,0,0,
                 0x34,1,0,0x35,0,0,0,0,
                 0x17,0,0,0x33,99,1,0x23,
                 0x40,0x41,0,0,0x23,0x42,0x23,0x43,0x38};
    N2System::NsxSubroutine helper;
    helper.name = "helper";
    helper.kind = N2System::NsxSubroutineKind::Function;
    helper.code = {0x17,0,0,0x1b,0x19,0,0,0x38};
    module->subroutines = {main,helper};
    auto external = std::make_shared<N2System::NsxModule>();
    external->name = "external";
    N2System::NsxSubroutine imported;
    imported.name = "main"; imported.code = {0x12,0x1a,1,0,0x38};
    external->subroutines = {imported};
    N2System::NsxVm vm;
    vm.setModuleLoader([&](std::string_view name) -> N2System::NsxVm::Module {
      return name == "external" ? external : nullptr;
    });
    bool dispatched=false, selected=false;
    vm.setDispatcher([&](N2System::NsxVm &ctx, uint8_t id,
                         const std::vector<N2System::NsxValue> &args)
                         -> std::optional<N2System::NsxDispatchResult> {
      require(id == 99 && args.size() == 1 && args[0].number == 2 &&
              args[0].ref && args[0].ref->index == 0, "NSX builtin slot reference");
      ctx.setSlot(args[0].ref->index,N2System::NsxValue::numeric(7));
      dispatched=true;
      return N2System::NsxDispatchResult{};
    });
    vm.setChoiceQuery([](std::string_view choice) { return choice == "choice"; });
    vm.setSelectEnd([&] { selected=true; });
    require(vm.boot(module,"main"), "NSX boot");
    require(vm.run(2) == 2 && vm.state() == N2System::NsxRunState::Ready,
            "NSX instruction budget");
    vm.run(100);
    require(vm.state() == N2System::NsxRunState::Yielded &&
            dispatched && vm.getSlot(0).number == 7 &&
            vm.getSlot(1,true).asBool() == true &&
            !selected, "NSX calls, dispatch and select yield");
    vm.run(100);
    require(vm.state() == N2System::NsxRunState::Finished && selected,
            "NSX resume and return");

    auto bad=std::make_shared<N2System::NsxModule>();
    bad->name="bad";
    N2System::NsxSubroutine sub; sub.name="main";
    sub.code={0x30,0,0};
    bad->subroutines={sub};
    require(vm.boot(bad,"main") && vm.run(50)==50 &&
            vm.state()==N2System::NsxRunState::Ready, "NSX infinite loop budget");
    bad->subroutines[0].code={0x30,0xff,0x7f};
    require(vm.boot(bad,"main"), "NSX bad jump boot");
    vm.run(10);
    require(vm.state()==N2System::NsxRunState::Faulted &&
            vm.error().find("jump")!=std::string::npos, "NSX bad jump diagnostic");
    bad->subroutines[0].code={0x23};
    require(vm.boot(bad,"main"), "NSX bad stack boot");
    vm.run(10);
    require(vm.state()==N2System::NsxRunState::Faulted &&
            vm.error().find("underflow")!=std::string::npos, "NSX stack underflow");
  }

  // 3. Test .nsb bytecode execution: vars, arithmetic, texture, PreCreate,
  // WaitKey, Phone
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    addInsn(nsb, 1, 0x094, {"chapter.main"});
    addInsn(nsb, 2, 0x0d0, {"INT", "40"});
    addInsn(nsb, 3, 0x0d0, {"INT", "2"});
    addInsn(nsb, 4, 0x0a5, {}); // 40 + 2
    addInsn(nsb, 5, 0x0b0, {"$answer"});
    addInsn(nsb, 6, 0x08e, {});
    // CreateTexture("bg", 100, 0, 0, "cg/bg/bg01a.jpg")
    addInsn(nsb, 7, 0x0d0, {"STRING", "bg"});
    addInsn(nsb, 8, 0x0d0, {"INT", "100"});
    addInsn(nsb, 9, 0x0d0, {"INT", "0"});
    addInsn(nsb, 10, 0x0d0, {"INT", "0"});
    addInsn(nsb, 11, 0x0d0, {"STRING", "cg/bg/bg01a.jpg"});
    addInsn(nsb, 12, 0x00d, {"bg", "100", "0", "0", "cg/bg/bg01a.jpg"});
    addInsn(nsb, 13, 0x08e, {});
    // AddressBookSet("PhID_MAY")
    addInsn(nsb, 14, 0x0d0, {"STRING", "PhID_MAY"});
    addInsn(nsb, 15, 0x0f8, {"PhID_MAY"});
    addInsn(nsb, 16, 0x08e, {});
    // PreCreate
    addInsn(nsb, 17, 0x0d8,
            {"text00010", "@box00",
             "<PRE @box00>[text00010]\n<voice name=\"Okabe\" "
             "src=\"voice/oka_0001\">\nHello!"});
    // WaitKey
    addInsn(nsb, 18, 0x03a, {});
    addInsn(nsb, 19, 0x0d4, {"chapter.main"});

    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &nsbOut, Bytes &mapOut) {
      nsbOut = nsb;
      mapOut = map;
      return true;
    });
    require(vm.boot("nss/0_boot.nss"), "boot failed");
    vm.step();

    require(vm.findVar("$answer") != nullptr &&
                vm.findVar("$answer")->asInt() == 42,
            "arithmetic/assign failed");
    const auto *bg = vm.sceneGraph().findEntity("bg");
    require(bg != nullptr && bg->imagePath == "cg/bg/bg01a.jpg",
            "CreateTexture failed");
    require(vm.phoneState().addressBook.count("PhID_MAY") == 1,
            "AddressBookSet failed");
    require(vm.dialogueSystem().speaker() == "Okabe",
            "dialogue speaker failed");
    require(vm.dialogueSystem().fullText() == "Hello!", "dialogue text failed");
    require(vm.waitingForKey(), "WaitKey did not pause");

    const auto beforeSave = vm.saveState();
    require(!beforeSave.runtimeBlob.empty(),
            "Runtime snapshot must be present");
    const auto jsonSave = N2System::SaveStateCodec::serializeJson(beforeSave);
    N2System::SaveData fromJson;
    require(N2System::SaveStateCodec::deserializeJson(jsonSave, fromJson),
            "JSON save must parse valid generated data");
    require(fromJson.runtimeBlob == beforeSave.runtimeBlob &&
                fromJson.integers == beforeSave.integers &&
                fromJson.strings == beforeSave.strings &&
                fromJson.backlog.size() == beforeSave.backlog.size(),
            "JSON debug save must round-trip full VM state and backlog");
    N2System::SaveData malformed;
    malformed.chapterName = "do not overwrite";
    require(!N2System::SaveStateCodec::deserializeJson(
                R"({"chapter":"ok","strings":{"bad":"\q"}})", malformed) &&
                malformed.chapterName == "do not overwrite",
            "Malformed JSON escapes must fail without modifying output");
    const auto saveBytes =
        N2System::SaveStateCodec::serializeBinary(beforeSave);
    N2System::SaveData parsed;
    require(N2System::SaveStateCodec::deserializeBinary(saveBytes, parsed),
            "Versioned N2SV must deserialize");
    require(parsed.runtimeBlob == beforeSave.runtimeBlob,
            "Runtime snapshot must round-trip without mutation");

    N2System::NsbVm loadedVm;
    loadedVm.setLoader([&](std::string_view, Bytes &nsbOut, Bytes &mapOut) {
      nsbOut = nsb;
      mapOut = map;
      return true;
    });
    require(loadedVm.boot("nss/0_boot.nss"), "restore VM boot failed");
    require(loadedVm.loadState(parsed), "VM restore failed");
    require(loadedVm.findVar("$answer") &&
                loadedVm.findVar("$answer")->asInt() == 42,
            "Runtime restore must preserve variables");
    require(loadedVm.phoneState().addressBook.count("PhID_MAY") == 1,
            "Runtime restore must preserve phone state");
    const auto *restoredBg = loadedVm.sceneGraph().findEntity("bg");
    require(restoredBg && restoredBg->imagePath == "cg/bg/bg01a.jpg",
            "Runtime restore must preserve image path and entity type");
    require(loadedVm.waitingForKey() &&
                loadedVm.dialogueSystem().fullText() == "Hello!" &&
                loadedVm.dialogueSystem().backlog().size() ==
                    vm.dialogueSystem().backlog().size(),
            "Runtime restore must preserve wait and dialogue/backlog state");

    auto truncated = saveBytes;
    truncated.pop_back();
    N2System::SaveData untouched;
    untouched.chapterName = "must-remain-unchanged";
    require(
        !N2System::SaveStateCodec::deserializeBinary(truncated, untouched) &&
            untouched.chapterName == "must-remain-unchanged",
        "Truncated save must fail atomically");
    auto corrupt = parsed;
    corrupt.runtimeBlob[0] ^= 0xff;
    require(!loadedVm.loadState(corrupt), "Invalid snapshot header rejected");

    loadedVm.advance();
    loadedVm.advance();
    loadedVm.step();
    require(loadedVm.finished(), "Restored VM must resume at original PC");

    vm.advance(); // finish typing
    vm.advance(); // clear WaitKey
    vm.step();
    require(vm.finished(), "VM should finish cleanly");
  }

  // The worker can spawn another process while the VM still holds a
  // reference to that worker. A std::vector<Thread> invalidated the reference.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    auto ins = [&](uint16_t opcode, std::vector<std::string> args) {
      addInsn(nsb, static_cast<uint32_t>(nsb.size() + 1), opcode, args);
    };
    ins(0x094, {"chapter.main"});
    const auto literal = [&](std::string v) { ins(0x0d0, {"STRING", v}); };
    literal("workerA");
    literal("0");
    literal("0");
    literal("0");
    literal("fnA");
    ins(0x009, {"workerA", "0", "0", "0", "fnA"});
    literal("workerA");
    literal("start");
    ins(0x023, {"workerA", "start"});
    ins(0x03a, {});
    ins(0x097, {"fnA"});
    literal("workerB");
    literal("0");
    literal("0");
    literal("0");
    literal("fnB");
    ins(0x009, {"workerB", "0", "0", "0", "fnB"});
    literal("workerB");
    literal("start");
    ins(0x023, {"workerB", "start"});
    ins(0x0d7, {});
    ins(0x097, {"fnB"});
    ins(0x0d0, {"INT", "77"});
    ins(0x0b0, {"$workerValue"});
    ins(0x0d7, {});

    N2System::NsbVm scheduler;
    scheduler.setLoader([&](std::string_view, Bytes &nsbOut, Bytes &mapOut) {
      nsbOut = nsb;
      mapOut = map;
      return true;
    });
    require(scheduler.boot("nss/0_boot.nss"), "scheduler boot");
    scheduler.step(4096);
    require(scheduler.threadCount() == 2,
            "Main creates workerA; workerA must await the next scheduler tick");
    require(!scheduler.findVar("$workerValue"),
            "New processes must not execute during their creator's frame");
    scheduler.step(4096);
    require(scheduler.threadCount() == 3,
            "workerA can spawn workerB without invalidating its own frame");
    require(!scheduler.findVar("$workerValue"),
            "workerB must wait until the next scheduler tick");
    scheduler.step(4096);
    require(scheduler.findVar("$workerValue") &&
                scheduler.findVar("$workerValue")->asInt() == 77,
            "Independently scheduled workerB runs on its next VM frame");
  }

  // Replace native built-in stubs with real media clock and persistence
  // callbacks, and verify the UTC-independent local date structure.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    auto emit = [&](uint16_t op, std::vector<std::string> args) {
      addInsn(nsb, uint32_t(nsb.size() + 1), op, args);
    };
    const auto literal = [&](std::string type, std::string value) {
      emit(0x0d0, {std::move(type), std::move(value)});
    };
    emit(0x094, {"chapter.main"});
    literal("STRING", "movie/test.ngs");
    emit(0x05e, {"movie/test.ngs"});
    emit(0x0b0, {"$remain"});
    emit(0x08e, {});
    literal("STRING", "movie/test.ngs");
    emit(0x05f, {"movie/test.ngs"});
    emit(0x0b0, {"$duration"});
    emit(0x08e, {});
    literal("STRING", "movie/test.ngs");
    emit(0x060, {"movie/test.ngs"});
    emit(0x0b0, {"$passage"});
    emit(0x08e, {});
    literal("INT", "5");
    emit(0x052, {"5"});
    emit(0x0b0, {"$savePresent"});
    emit(0x08e, {});
    emit(0x056, {"$year", "$month", "$day", "$hour", "$minute", "$second"});
    emit(0x06c, {});
    emit(0x0b0, {"$elapsed"});
    emit(0x0d4, {"chapter.main"});
    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &out, Bytes &debug) {
      out = nsb;
      debug = map;
      return true;
    });
    int mediaCalls = 0;
    vm.setMediaTimeQuery([&](std::string_view key, N2System::MediaTimeKind k) {
      require(key == "movie/test.ngs", "Media query must preserve asset key");
      ++mediaCalls;
      return std::int64_t(k == N2System::MediaTimeKind::Remaining  ? 2000
                          : k == N2System::MediaTimeKind::Duration ? 9000
                                                                   : 7000);
    });
    vm.setSaveExistsQuery([](std::uint32_t slot) { return slot == 5; });
    require(vm.boot("nss/0_boot.nss"), "Builtins test boot");
    vm.update(7.5f);
    vm.step(4096);
    const auto value = [&vm](const char *name) -> std::int64_t {
      auto *v = vm.findVar(name);
      require(v != nullptr, "Built-in result missing");
      return v->asInt();
    };
    require(mediaCalls == 3 && value("$remain") == 2000 &&
                value("$duration") == 9000 && value("$passage") == 7000,
            "Native media time built-ins must report player clocks");
    require(value("$savePresent") == 1,
            "ExistSave must consult real storage callback");
    require(value("$elapsed") == 7,
            "Time builtin returns process elapsed seconds");
    require(value("$year") >= 2020 && value("$year") < 2200 &&
                value("$month") >= 1 && value("$month") <= 12 &&
                value("$day") >= 1 && value("$day") <= 31 &&
                value("$hour") >= 0 && value("$hour") < 24,
            "DateTime writes all six calendar outputs");
  }

  // Verify actual N2System opcodes, not just the SceneGraph helper methods:
  // libnpa maps SetShade=0x02d and SetTone=0x02e in retail NSB scripts.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    const auto add = [&](uint16_t op, std::vector<std::string> args) {
      addInsn(nsb, uint32_t(nsb.size() + 1), op, args);
    };
    const auto string = [&](const char *value) {
      add(0x0d0, {"STRING", value});
    };
    add(0x094, {"chapter.main"});
    string("fx");
    string("Monochrome");
    add(0x02e, {"fx", "Monochrome"});
    add(0x08e, {});
    string("fx");
    string("Heavy");
    add(0x02d, {"fx", "Heavy"});
    add(0x08e, {});
    add(0x0d4, {"chapter.main"});
    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &script, Bytes &symbols) {
      script = nsb;
      symbols = map;
      return true;
    });
    require(vm.boot("nss/0_boot.nss"), "Effects opcode test boot");
    vm.sceneGraph().createEntity("fx", N2System::EntityType::Sprite);
    vm.step(4096);
    const auto *effect = vm.sceneGraph().findEntity("fx");
    require(effect && effect->monochrome && effect->boxBlurPasses == 16,
            "NSB SetTone and SetShade apply grayscale + heavy blur");
    const std::vector<N2System::BezierSegment> path{
        {{0, 0}, {0, 0}, {100, 0}, {100, 0}},
        {{100, 0}, {100, 0}, {100, 100}, {100, 100}}};
    require(vm.sceneGraph().compositeBezierMoveEntity("fx", path, 2000),
            "composite movement starts");
    vm.sceneGraph().update(0.5f);
    vm.audioSystem().playBgm("test.ogg", true);
    vm.audioSystem().fadeVolume(N2System::AudioChannelKind::Bgm, 0.25f, 1000);
    vm.audioSystem().update(0.5f);
    auto saved = vm.saveState();
    N2System::NsbVm restored;
    restored.setLoader([&](std::string_view, Bytes &script, Bytes &symbols) {
      script = nsb;
      symbols = map;
      return true;
    });
    require(restored.boot("nss/0_boot.nss") && restored.loadState(saved),
            "Effect state must resume across a full VM snapshot");
    const auto *restoredEffect = restored.sceneGraph().findEntity("fx");
    require(restoredEffect && restoredEffect->monochrome &&
                restoredEffect->boxBlurPasses == 16,
            "Saved scene retains shader effect selection");
    require(restoredEffect->compositeMovePath.size() == 2,
            "composite path survives snapshot");
    restored.sceneGraph().update(1.0f);
    require(restoredEffect->x == 100 && restoredEffect->y == 50,
            "composite path resumes from saved elapsed time");
    require(restored.audioSystem().bgmChannel().volume == 0.625f,
            "audio ramp midpoint preserved");
    require(restored.audioSystem().getVolume(N2System::AudioChannelKind::Bgm) == 0.25f,
            "audio master volume preserved");
    restored.audioSystem().update(0.25f);
    require(restored.audioSystem().bgmChannel().volume == 0.4375f,
            "audio ramp resumes without gain discontinuity");
  }

  // Save/Load/DeleteSaveFile must be emitted as deferred operations: the
  // runtime must never overwrite a Thread while execInstruction references it.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    auto emit = [&](uint16_t opcode, std::vector<std::string> args) {
      addInsn(nsb, uint32_t(nsb.size() + 1), opcode, args);
    };
    emit(0x094, {"chapter.main"});
    emit(0x0d0, {"INT", "9"});
    emit(0x04f, {"9"}); // Save
    emit(0x0d0, {"INT", "42"});
    emit(0x0b0, {"$afterSave"});
    emit(0x0d0, {"INT", "9"});
    emit(0x050, {"9"}); // Load
    emit(0x0d0, {"INT", "9"});
    emit(0x051, {"9"}); // DeleteSaveFile
    emit(0x0d4, {"chapter.main"});

    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &script, Bytes &symbols) {
      script = nsb;
      symbols = map;
      return true;
    });
    require(vm.boot("nss/0_boot.nss"), "Deferred file I/O VM boot");
    vm.step();
    require(!vm.findVar("$afterSave") && vm.step() == 0,
            "Pending save suspends opcode execution until runtime consumes it");
    auto save = vm.takePendingSaveAction();
    require(save && save->kind == N2System::SaveActionKind::Save &&
                save->slot == 9,
            "Save opcode enqueues correct slot");
    vm.step();
    require(vm.findVar("$afterSave") && vm.findVar("$afterSave")->asInt() == 42,
            "VM resumes after native save without losing its PC");
    auto load = vm.takePendingSaveAction();
    require(load && load->kind == N2System::SaveActionKind::Load &&
                load->slot == 9,
            "Load opcode enqueues safe deferred restore");
    vm.step();
    auto del = vm.takePendingSaveAction();
    require(del && del->kind == N2System::SaveActionKind::Delete &&
                del->slot == 9,
            "DeleteSaveFile enqueues safe file removal");
    vm.step();
    require(vm.finished(), "Deferred save opcodes preserve control flow");
  }

  // JSON debug saves need strict Unicode handling, escaped control characters
  // and preservation of the caller's state on bad input.
  {
    N2System::SaveData data;
    data.chapterName = "chapter/日本語";
    data.activeSpeaker = "A\"B\\C";
    data.activeText = "Line one\nLine two\nあ🌸";
    data.strings["quote\"key"] = "value\nwith\ttabs";
    data.integers["$negative"] = -42;
    data.flags["#saved"] = true;
    data.backlog.push_back({"声", "UTF-8 🌸", "voice/test.ogg"});
    data.runtimeBlob = {0, 1, 2, 255, 17};
    const std::string json = N2System::SaveStateCodec::serializeJson(data);
    N2System::SaveData restored;
    require(N2System::SaveStateCodec::deserializeJson(json, restored),
            "JSON with quotes, unicode and control characters must parse");
    require(
        restored.chapterName == data.chapterName &&
            restored.activeText == data.activeText &&
            restored.activeSpeaker == data.activeSpeaker &&
            restored.strings == data.strings && restored.flags == data.flags &&
            restored.integers == data.integers &&
            restored.runtimeBlob == data.runtimeBlob &&
            restored.backlog.size() == 1 && restored.backlog[0].speaker == "声",
        "JSON save must round-trip every text/map/blob field");
    N2System::SaveData unicode;
    require(N2System::SaveStateCodec::deserializeJson(
                R"({"chapter":"\u65e5\u672c","activeText":"\ud83c\udf38"})",
                unicode) &&
                unicode.chapterName == "日本" && unicode.activeText == "🌸",
            "UTF-16 escaped Japanese and surrogate pair decode to UTF-8");
    require(!N2System::SaveStateCodec::deserializeJson(
                R"({"chapter":"ok","activeText":"\ud800"})", unicode),
            "Unpaired surrogate must be rejected");
    require(!N2System::SaveStateCodec::deserializeJson(
                R"({"chapter":"ok","position":-1})", unicode),
            "Negative save position must be rejected");
    require(!N2System::SaveStateCodec::deserializeJson(
                R"({"chapter":"ok","chapter":"duplicate"})", unicode),
            "Duplicate JSON keys must be rejected");
  }

  // Steins;Gate title BGM + prologue movie regressions. Retail sys_title.nsb
  // starts its BGM with Request("@BGM04", "Play") from function.SoundPlay after
  // InitBGM created dozens of muted BGM entities. CreateSound must not start
  // them all, entity-path queries ("@BGM04") must resolve, and per-entity
  // volume/loop changes must reach the single playback channel.
  {
    Bytes nsb, map;
    addMap(map, 0, "chapter.main");
    auto emit = [&](std::uint16_t op, std::vector<std::string> args) {
      addInsn(nsb, static_cast<std::uint32_t>(nsb.size() + 1), op,
              std::move(args));
    };
    auto lit = [&](const std::string &value) {
      emit(0x0d0, {"STRING", value});
    };
    emit(0x094, {"chapter.main"});

    // CreateSound only creates a muted entity.
    lit("BGM04");
    lit("BGM");
    lit("sound/bgm/bgm04");
    emit(0x011, {"BGM04", "BGM", "sound/bgm/bgm04"});
    emit(0x08e, {});

    // InitBGM-style initial mute; this must not poison the shared master gain.
    lit("@BGM04");
    lit("0");
    lit("0");
    lit("0");
    emit(0x043, {"@BGM04", "0", "0", "0"});
    emit(0x08e, {});

    // Request(Play) is the only thing that starts the BGM.
    lit("@BGM04");
    lit("Play");
    emit(0x023, {"@BGM04", "Play"});
    emit(0x08e, {});

    // SoundPlay's fade-in to full volume.
    lit("@BGM04");
    lit("1000");
    lit("1000");
    lit("0");
    emit(0x043, {"@BGM04", "1000", "1000", "0"});
    emit(0x08e, {});

    // SetLoop(false) must retarget the playing channel, not be discarded.
    lit("@BGM04");
    lit("false");
    emit(0x046, {"@BGM04", "false"});
    emit(0x08e, {});

    // "Disused" means destroy-when-idle; it must not stop the music.
    lit("@BGM04");
    lit("Disused");
    emit(0x023, {"@BGM04", "Disused"});
    emit(0x08e, {});

    // function.SetMovie($MOVIESG) writes a global parameter, then
    // function.WaitMovie() reads it back with RemainTime - exactly the
    // CreateMovieSG / MovieWaitSG pair used by sg00_01.nsb. Declarations are
    // appended after EndChapter below, as in real compiled NSB scripts.
    lit("movie01");
    emit(0x0ce, {"SetMovie", "$MOVIESG"});
    emit(0x08e, {});
    emit(0x0ce, {"WaitMovie"});
    emit(0x08e, {});

    // CreateMovieSG passes bare parameter names as literal strings: the loop
    // flag and, crucially for the black-intro regression, the render priority.
    lit("false");
    emit(0x0b0, {"loopFlag"});
    emit(0x08e, {});
    lit("9900");
    emit(0x0b0, {"prioVar"});
    emit(0x08e, {});
    // The retail black background that used to cover the movie (z=100).
    lit("BGBUF1");
    lit("100");
    lit("0");
    lit("0");
    lit("cg/bg/BG_BLACK.jpg");
    emit(0x00d, {"BGBUF1", "100", "0", "0", "cg/bg/BG_BLACK.jpg"});
    emit(0x08e, {});
    lit("movie01");
    lit("prioVar");
    lit("0");
    lit("0");
    lit("loopFlag");
    lit("false");
    lit("dx/prologue01.ngs");
    lit("false");
    emit(0x012, {"movie01", "prioVar", "0", "0", "loopFlag", "false",
                 "dx/prologue01.ngs", "false"});
    emit(0x08e, {});
    lit("movie01");
    lit("Play");
    emit(0x023, {"movie01", "Play"});
    emit(0x08e, {});

    emit(0x0d4, {"chapter.main"}); // EndChapter; declarations follow.
    emit(0x097, {"function.SetMovie", "$MOVIESG"});
    emit(0x0d7, {});
    emit(0x097, {"function.WaitMovie"});
    emit(0x0d1, {"$MOVIESG"});
    emit(0x05e, {"$MOVIESG"});
    emit(0x08e, {});
    emit(0x0d7, {});

    N2System::NsbVm vm;
    vm.setLoader([&](std::string_view, Bytes &out, Bytes &debug) {
      out = nsb;
      debug = map;
      return true;
    });
    std::string mediaQuery;
    vm.setMediaTimeQuery([&](std::string_view query, N2System::MediaTimeKind) {
      mediaQuery = std::string(query);
      return 9000;
    });
    require(vm.boot("nss/0_boot.nss"), "BGM/movie regression boot failed");
    vm.step(4096);
    vm.update(1.1f);

    const auto &bgm = vm.audioSystem().bgmChannel();
    require(bgm.isPlaying, "Request(Play) must start the title BGM");
    require(bgm.assetPath == "sound/bgm/bgm04.ogg",
            "Request must resolve the @BGM04 entity-path query");
    require(bgm.fadeElapsed >= bgm.fadeDuration, "BGM fade must complete");
    require(bgm.volume > 0.99f,
            "SetVolume(1000) must make the title BGM audible");
    require(!bgm.loop, "SetLoop(false) must update the playing BGM channel");
    require(bgm.isPlaying, "Request(Disused) must not stop the BGM channel");
    require(mediaQuery == "movie01",
            "Function parameters must survive return for MovieWaitSG");
    const auto *movie = vm.sceneGraph().findEntity("movie01");
    require(movie && !movie->movieLoop,
            "CreateMovie must resolve the 'loopFlag' variable argument");
    require(movie && movie->z == 9900.0f,
            "CreateMovie must resolve the 'prioVar' argument to z=9900 so the "
            "prologue renders above the black background");
    bool movieAfterBackground = false;
    const auto &order = vm.sceneGraph().renderOrder();
    auto bgIt = std::find(order.begin(), order.end(), "BGBUF1");
    auto mvIt = std::find(order.begin(), order.end(), "movie01");
    if (bgIt != order.end() && mvIt != order.end())
      movieAfterBackground = mvIt > bgIt;
    require(movieAfterBackground,
            "Prologue movie must render after the black background sprite");
    require(vm.activeMovie().active &&
                vm.activeMovie().path == "dx/prologue01.ngs" &&
                !vm.activeMovie().loop,
            "Post-START prologue movie must be requested as non-looping");
  }

  std::cout << "N2System NsbVm tests passed\n";
  return 0;
}
