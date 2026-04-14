#include "my_semantic.h"
#include "my_sintaxer.h"
#include <bits/stdc++.h>

using namespace std;

int main() {
  Sintaxer parser("main.uwu");
  if (!parser.parse()) {
    cerr << "Parse error: " << parser.error() << "\n";
    return 1;
  }
  SemanticAnalyzer sema;
  if (!sema.analyze(parser.root())) {
    cerr << "Semantic error: " << sema.error() << "\n";
    return 1;
  }
  parser.print_ast();
  return 0;
}
