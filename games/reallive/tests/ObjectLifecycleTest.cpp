// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include "RealLiveObjectLifecycle.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace RealLive;
static void check(bool ok, const char *message) {
  if (!ok) throw std::runtime_error(message);
}
int main() {
  struct Sprite { bool wipeCopy = false; int value = 0; };
  std::map<int, Sprite> fg{{1,{true,10}},{2,{false,20}},{3,{true,30}}};
  std::map<int, Sprite> bg{{3,{false,31}},{4,{true,40}}};
  promoteObjectLayer(fg,bg);
  check(bg.empty() && fg.size() == 3, "promote and remove ordinary foreground");
  check(fg.at(1).value == 10 && fg.at(3).value == 31 &&
        fg.at(4).value == 40 && !fg.count(2), "wipe copy and replacement");
  promoteObjectLayer(fg,bg);
  check(fg.size() == 2 && fg.count(1) && fg.count(4), "second promotion");
  std::vector<int> ids;
  forObjectRange(2,4,[&](int id){ids.push_back(id);});
  forObjectRange(4,2,[&](int id){ids.push_back(id);});
  forObjectCount(5,2,[&](int id){ids.push_back(id);});
  check(ids == std::vector<int>({2,3,4,5,6}), "inclusive range/count");
  bool rejected = false;
  try {forObjectCount(65535,2,[&](int id){ids.push_back(id);});}
  catch (const std::out_of_range &) {rejected = true;}
  check(rejected && ids.size() == 5, "validate before mutation");
  forObjectRange(65535,65535,[&](int id){ids.push_back(id);});
  check(ids.back() == 65535, "maximum object id");
  std::cout << "RealLive object lifecycle tests passed\n";
}
