// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <N2System/NsxModule.hpp>
#include <N2System/NsxSymbols.hpp>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <iomanip>
#include <locale>
#include <memory>
#include <sstream>
#include <unordered_map>

namespace N2System {

// Distinct from NsbValue: NSX preserves the compiler's float32, boolean,
// null, built-in constant and delta types and carries references to slots.
enum class NsxValueKind : uint8_t {
  Null = 1, Number = 2, Delta = 3, Boolean = 4, String = 5,
  Constant = 6, Bezier = 7
};
struct NsxSlotRef {
  uint16_t index = 0;
  bool flag = false;
};
struct NsxCoordinate {
  NsxValueKind kind = NsxValueKind::Number;
  float number = 0;
  uint8_t constant = 0;
};
using NsxBezierSegment = std::array<NsxCoordinate, 8>; // x,y pairs P0..P3
struct NsxValue {
  NsxValueKind kind = NsxValueKind::Null;
  float number = 0;
  uint8_t constant = 0;
  std::string text;
  std::optional<NsxSlotRef> ref;
  std::shared_ptr<const std::vector<NsxBezierSegment>> curve;

  static NsxValue numeric(float n, bool delta = false) {
    NsxValue v; v.kind = delta ? NsxValueKind::Delta : NsxValueKind::Number;
    v.number = n; return v;
  }
  static NsxValue boolean(bool b) {
    NsxValue v; v.kind = NsxValueKind::Boolean; v.number = b ? 1 : 0; return v;
  }
  static NsxValue string(std::string s) {
    NsxValue v; v.kind = NsxValueKind::String; v.text = std::move(s); return v;
  }
  static NsxValue builtin(uint8_t c) {
    NsxValue v; v.kind = NsxValueKind::Constant; v.constant = c; return v;
  }
  std::optional<float> asNumber() const {
    if (kind == NsxValueKind::Number || kind == NsxValueKind::Boolean)
      return number;
    if (kind == NsxValueKind::Constant) return static_cast<float>(constant);
    if (kind == NsxValueKind::String && text.empty()) return 0.0f;
    return std::nullopt;
  }
  std::optional<bool> asBool() const {
    if (kind == NsxValueKind::Number || kind == NsxValueKind::Boolean)
      return number > 0;
    return std::nullopt;
  }
  std::string asString() const {
    if (kind == NsxValueKind::String) return text;
    if (kind == NsxValueKind::Null) return "null";
    if (kind == NsxValueKind::Boolean) return number > 0 ? "true" : "false";
    if (kind == NsxValueKind::Constant) {
      const auto name = nsxConstantName(constant);
      if (name.empty()) throw std::runtime_error("unknown NSX constant");
      return std::string(name);
    }
    if (kind == NsxValueKind::Bezier)
      throw std::runtime_error("cannot stringify NSX curve");
    std::ostringstream s;
    s.imbue(std::locale::classic());
    if (kind == NsxValueKind::Delta) s << '@';
    s << std::setprecision(std::numeric_limits<float>::max_digits10) << number;
    return s.str();
  }
};

enum class NsxRunState { Ready, Yielded, Finished, Faulted };
struct NsxDispatchResult {
  NsxValue value;
  bool yield = false;
  bool finish = false;
};
class NsxVm {
public:
  using Module = std::shared_ptr<const NsxModule>;
  using Dispatch = std::function<std::optional<NsxDispatchResult>(
      NsxVm &, uint8_t, const std::vector<NsxValue> &)>;
  using LoadModule = std::function<Module(std::string_view)>;
  using Pressed = std::function<bool(std::string_view)>;
  using Activate = std::function<void(const NsxModule &, const NsxDialogueBlock &)>;
  // A scene call asks the host scheduler to spawn a separate execution context.
  using SpawnScene = std::function<bool(Module, uint16_t)>;

  void setDispatcher(Dispatch f) { dispatch_ = std::move(f); }
  void setModuleLoader(LoadModule f) { loader_ = std::move(f); }
  void setChoiceQuery(Pressed f) { pressed_ = std::move(f); }
  void setSelectEnd(std::function<void()> f) { selectEnd_ = std::move(f); }
  void setDialogueActivation(Activate f) { activate_ = std::move(f); }
  void setSceneSpawner(SpawnScene f) { spawn_ = std::move(f); }

  bool boot(Module module, std::string_view name) {
    frames_.clear(); stack_.clear(); curve_.clear(); buildingCurve_ = false;
    variables_.clear(); flags_.clear(); error_.clear();
    selectResult_ = false; currentBox_.clear(); currentBlock_.clear();
    state_ = NsxRunState::Ready;
    if (module) {
      for (std::size_t i = 0; i < module->subroutines.size(); ++i) {
        if (module->subroutines[i].name == name && i <= 0xffffu) {
          frames_.push_back({std::move(module), static_cast<uint16_t>(i), 0});
          return true;
        }
      }
    }
    state_ = NsxRunState::Faulted; error_ = "NSX entry point not found"; return false;
  }
  NsxRunState state() const { return state_; }
  const std::string &error() const { return error_; }
  const std::vector<NsxValue> &stack() const { return stack_; }
  std::string_view currentBox() const { return currentBox_; }
  std::string_view currentBlock() const { return currentBlock_; }
  NsxValue getSlot(uint16_t index, bool flag = false) const {
    const auto &slots = flag ? flags_ : variables_;
    const auto it = slots.find(index);
    return it == slots.end() ? NsxValue::numeric(0) : it->second;
  }
  void setSlot(uint16_t index, NsxValue value, bool flag = false) {
    value.ref.reset();
    (flag ? flags_ : variables_)[index] = std::move(value);
  }

  // Each invocation executes at most budget instructions, including jumps.
  // Yield is cooperative: the host decides when a suspended script may run.
  std::size_t run(std::size_t budget) {
    if (state_ == NsxRunState::Finished || state_ == NsxRunState::Faulted ||
        budget == 0) return 0;
    state_ = NsxRunState::Ready;
    std::size_t executed = 0;
    while (executed < budget && state_ == NsxRunState::Ready) {
      if (frames_.empty()) { state_ = NsxRunState::Finished; break; }
      const auto frame = frames_.back();
      const auto &sub = frame.module->subroutines[frame.subroutine];
      try {
        instruction();
        ++executed;
      } catch (const std::exception &e) {
        error_ = frame.module->name + "::" + sub.name + " +" +
                 std::to_string(frame.pc) + ": " + e.what();
        state_ = NsxRunState::Faulted;
      }
    }
    return executed;
  }

private:
  struct Frame { Module module; uint16_t subroutine; std::size_t pc; };
  static constexpr std::size_t kMaxStack = 65536, kMaxFrames = 1024;
  std::vector<Frame> frames_;
  std::vector<NsxValue> stack_;
  std::unordered_map<uint16_t, NsxValue> variables_, flags_;
  std::vector<NsxBezierSegment> curve_;
  bool buildingCurve_ = false, selectResult_ = false;
  std::string currentBox_, currentBlock_, error_;
  NsxRunState state_ = NsxRunState::Finished;
  Dispatch dispatch_;
  LoadModule loader_;
  Pressed pressed_;
  Activate activate_;
  SpawnScene spawn_;
  std::function<void()> selectEnd_;

  void push(NsxValue v) {
    nsx_detail::check(stack_.size() < kMaxStack, "NSX stack limit");
    stack_.push_back(std::move(v));
  }
  NsxValue pop() {
    nsx_detail::check(!stack_.empty(), "NSX stack underflow");
    auto v = std::move(stack_.back()); stack_.pop_back(); return v;
  }
  static float number(const NsxValue &v) {
    const auto n = v.asNumber();
    nsx_detail::check(n.has_value(), "expected NSX number");
    return *n;
  }
  static bool boolean(const NsxValue &v) {
    const auto b = v.asBool();
    nsx_detail::check(b.has_value(), "expected NSX boolean");
    return *b;
  }
  static bool equal(const NsxValue &a, const NsxValue &b) {
    const auto x = a.asNumber(), y = b.asNumber();
    if (x && y) return *x == *y;
    if (a.kind == NsxValueKind::String && b.kind == NsxValueKind::String)
      return a.text == b.text;
    return a.kind == NsxValueKind::Null && b.kind == NsxValueKind::Null;
  }
  static NsxValue binary(uint8_t op, const NsxValue &left, const NsxValue &right) {
    if (op == 5 || op == 6) return NsxValue::boolean(op == 5 ? equal(left,right) : !equal(left,right));
    if (op == 11 || op == 12) {
      const bool a = boolean(left), b = boolean(right);
      return NsxValue::boolean(op == 11 ? a && b : a || b);
    }
    if (op == 3 && (left.kind != NsxValueKind::Number || right.kind != NsxValueKind::Number)) {
      if (left.kind == NsxValueKind::String && left.text == "@" &&
          right.kind == NsxValueKind::Number)
        return NsxValue::numeric(right.number,true);
      return NsxValue::string(left.asString() + right.asString());
    }
    nsx_detail::check(left.kind == NsxValueKind::Number && right.kind == NsxValueKind::Number,
                      "invalid NSX numeric operands");
    const auto a = left.number, b = right.number;
    switch (op) {
    case 0: return NsxValue::numeric(a * b);
    case 1: return NsxValue::numeric(a / b);
    case 2: return NsxValue::numeric(std::fmod(a,b));
    case 3: return NsxValue::numeric(a + b);
    case 4: return NsxValue::numeric(a - b);
    case 7: return NsxValue::boolean(a <= b);
    case 8: return NsxValue::boolean(a >= b);
    case 9: return NsxValue::boolean(a < b);
    case 10: return NsxValue::boolean(a > b);
    default: throw std::runtime_error("unknown NSX binary operator");
    }
  }
  static NsxCoordinate coordinate(const NsxValue &v) {
    nsx_detail::check(v.kind == NsxValueKind::Number || v.kind == NsxValueKind::Delta ||
                      v.kind == NsxValueKind::Constant, "invalid NSX curve coordinate");
    return {v.kind, v.number, v.constant};
  }
  void call(Module module, uint16_t index) {
    nsx_detail::check(module && index < module->subroutines.size(), "invalid NSX call target");
    nsx_detail::check(frames_.size() < kMaxFrames, "NSX call depth limit");
    frames_.push_back({std::move(module), index, 0});
  }
  void instruction() {
    auto &frame = frames_.back();
    const auto module = frame.module;
    const auto &sub = module->subroutines[frame.subroutine];
    const auto start = frame.pc;
    nsx_detail::Reader r{sub.code, start, sub.code.size()};
    const auto op = r.u8();
    auto advance = [&] { frame.pc = r.pos; };
    switch (op) {
    case 0x00: break;
    case 0x10: case 0x11: push(NsxValue::numeric(op - 0x10)); break;
    case 0x12: case 0x13: push(NsxValue::boolean(op == 0x12)); break;
    case 0x14: push({}); break;
    case 0x15: push(NsxValue::string({})); break;
    case 0x16: {
      const auto type = r.u8();
      if (type == 2 || type == 3) {
        auto bits = r.u32(); float f;
        static_assert(sizeof(f) == sizeof(bits), "NSX requires float32");
        std::memcpy(&f, &bits, sizeof(f));
        push(NsxValue::numeric(f, type == 3));
      } else if (type == 5) {
        const auto *s = module->getString(r.u16());
        nsx_detail::check(s != nullptr, "invalid NSX string token");
        push(NsxValue::string(*s));
      } else if (type == 6) {
        push(NsxValue::builtin(r.u8()));
      } else throw std::runtime_error("invalid NSX immediate type");
      break;
    }
    case 0x17: case 0x18: {
      const auto index = r.u16(); const bool flag = op == 0x18;
      auto value = getSlot(index, flag); value.ref = NsxSlotRef{index,flag};
      push(std::move(value)); break;
    }
    case 0x19: case 0x1a: {
      const auto index = r.u16();
      setSlot(index, pop(), op == 0x1a); break;
    }
    case 0x1b: case 0x1c: case 0x1d: {
      const auto v = pop();
      nsx_detail::check(v.kind == NsxValueKind::Number, "invalid NSX unary operand");
      const auto n = v.number;
      push(NsxValue::numeric(op == 0x1b ? n + 1 : op == 0x1c ? n - 1 : -n));
      break;
    }
    case 0x1e: push(NsxValue::boolean(!boolean(pop()))); break;
    case 0x1f: {
      const auto v = pop();
      if (auto n = v.asNumber()) push(NsxValue::numeric(*n,true));
      else if (v.kind == NsxValueKind::String) push(NsxValue::string("@" + v.text));
      else throw std::runtime_error("invalid NSX delta operand");
      break;
    }
    case 0x20: case 0x21: case 0x22: {
      const uint8_t kind = op == 0x22 ? r.u8() : op == 0x20 ? 5 : 6;
      // The compiler emits RHS first, then LHS.
      const auto lhs = pop(); const auto rhs = pop();
      push(binary(kind,lhs,rhs)); break;
    }
    case 0x23: (void)pop(); break;
    case 0x30: case 0x31: case 0x32: {
      const auto raw = r.u16();
      const auto offset = raw < 0x8000 ? int32_t(raw) : int32_t(raw) - 65536;
      bool take = true;
      if (op != 0x30) take = boolean(pop()) == (op == 0x31);
      if (take) {
        const auto dest = static_cast<int64_t>(start) + offset;
        nsx_detail::check(dest >= 0 && static_cast<uint64_t>(dest) < sub.code.size(),
                          "NSX jump out of range");
        frame.pc = static_cast<std::size_t>(dest); return;
      }
      break;
    }
    case 0x33: {
      const auto id = r.u8(); const auto count = r.u8();
      nsx_detail::check(count <= stack_.size(), "NSX builtin argument underflow");
      nsx_detail::check(static_cast<bool>(dispatch_), "NSX builtin host missing");
      const auto first = stack_.end() - count;
      std::vector<NsxValue> args(first, stack_.end());
      const auto result = dispatch_(*this, id, args);
      if (!result) throw std::runtime_error("unsupported NSX builtin " + std::to_string(id));
      stack_.resize(stack_.size() - count);
      push(result->value);
      advance();
      if (result->finish) { frames_.clear(); state_ = NsxRunState::Finished; }
      else if (result->yield) state_ = NsxRunState::Yielded;
      return;
    }
    case 0x34: {
      const auto index = r.u16(); advance(); call(module,index); return;
    }
    case 0x35: case 0x36: case 0x37: {
      const auto import = r.u16(); const auto index = r.u16();
      nsx_detail::check(import < module->imports.size() && static_cast<bool>(loader_),
                        "invalid NSX import");
      auto external = loader_(module->imports[import]);
      nsx_detail::check(external && index < external->subroutines.size(), "missing NSX external target");
      if (op == 0x37) {
        nsx_detail::check(spawn_ && spawn_(external,index), "NSX scene scheduler missing");
        break;
      }
      advance(); call(std::move(external),index); return;
    }
    case 0x38:
      frames_.pop_back();
      if (frames_.empty()) state_ = NsxRunState::Finished;
      return;
    case 0x40: selectResult_ = false; break;
    case 0x41: {
      const auto *choice = module->getString(r.u16());
      nsx_detail::check(choice && static_cast<bool>(pressed_), "NSX choice host missing");
      const bool pressed = pressed_(*choice);
      selectResult_ = selectResult_ || pressed;
      push(NsxValue::boolean(pressed)); break;
    }
    case 0x42:
      push(NsxValue::boolean(selectResult_));
      advance(); state_ = NsxRunState::Yielded; return;
    case 0x43:
      if (selectEnd_) selectEnd_();
      break;
    case 0x44: curve_.clear(); buildingCurve_ = true; break;
    case 0x45: {
      nsx_detail::check(buildingCurve_ && curve_.size() < 8192, "invalid NSX curve segment");
      NsxBezierSegment segment;
      for (auto &point : segment) point = coordinate(pop());
      curve_.push_back(segment); break;
    }
    case 0x46: {
      nsx_detail::check(buildingCurve_ && !curve_.empty(), "empty NSX curve");
      // Segments were emitted in reverse order by the compiler.
      std::reverse(curve_.begin(),curve_.end());
      NsxValue v; v.kind = NsxValueKind::Bezier;
      v.curve = std::make_shared<const std::vector<NsxBezierSegment>>(std::move(curve_));
      curve_.clear(); buildingCurve_ = false; push(std::move(v)); break;
    }
    case 0x50: {
      const auto id = r.u16();
      nsx_detail::check(id < sub.dialogue.size(), "invalid NSX dialogue token");
      const auto &block = sub.dialogue[id];
      currentBox_ = block.box; currentBlock_ = "@" + block.name;
      if (activate_) activate_(*module,block);
      break;
    }
    default: throw std::runtime_error("unsupported NSX opcode " + std::to_string(op));
    }
    advance();
  }
};
} // namespace N2System
