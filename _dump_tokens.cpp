#include "my_lexer.h"
#include <bits/stdc++.h>
int main() {
  Lexer lx("main.uwu");
  while (true) {
    Token t = lx.get_token();
    if (t.value.empty())
      break;
    std::cout << t.value << "|" << t.name() << "\n";
  }
}
