#include <algorithm>
#include <bits/stdc++.h>

using namespace std;

typedef long long ll;
typedef unsigned long ul;

enum Token_Type {
  Identifier,
  Keyword,
  Number,
  String,
  Char,
  Operator,
  Unknown
};

class Token {

public:
  string value;
  Token_Type type = Unknown;
  int line = 1;
  int column = 1;

  string name() {
    switch (type) {
    case Identifier:
      return "Identifier";
    case Keyword:
      return "Keyword";
    case Number:
      return "Number";
    case String:
      return "String";
    case Char:
      return "Char";
    case Operator:
      return "Operator";
    default:
      return "Unknown";
    }
  }
};

class Lexer {
private:
  struct Node {
    bool term = false;
    // первое это то по чему мы переходим второе куда
    map<char, Node *> bor;
  };

  string kSourcePath = "main.uwu";

  // бор
  Node *root = new Node();

  void add_word(Node *v, const string &str) {
    // начинаем с корня
    Node *cur = v;
    for (char c : str) {
      // если в мапе есть буква то переходим по ней
      if (!cur->bor.count(c))
        // иначе создаём новый ноду и переходим в неё
        cur->bor[c] = new Node();
      cur = cur->bor[c];
    }
    // ставим в итоговой вершине true
    cur->term = true;
  }

  // проверка на то что есть ли это слово в боре
  bool is_keyword(Node *v, const string &str) {
    Node *cur = v;
    for (char c : str) {
      if (!cur->bor.count(c))
        return false;
      cur = cur->bor[c];
    }
    return cur->term;
  }

  // проверка на нормальные символы
  bool is_id_char(char c) {
    return isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '#';
  }

public:

  vector<Token> mass_token;
  Lexer(string s) : kSourcePath(s) {
    // инициализируем бор ключевыми словами
    vector<string> keywords = {"int",  "float", "string", "char",  "bool",
                               "void", "array", "for",    "while", "do",
                               "if",   "else",  "return", "break", "continue",
                               "true", "false", "cin",    "cout",  "endl",
                               "and",  "or"};
    for (auto k : keywords)
      add_word(root, k);
  }
  
  void add_token (Token a) {
    mass_token.push_back(a);
  }

  Token get_token() {
    // получаем наш исходный код
    static string source;

    // ставим итератор
    static size_t pos = 0;
    static int line = 1;
    static int column = 1;

    // считаем файл
    if (source.empty()) {
      ifstream in(kSourcePath);
      source.assign((istreambuf_iterator<char>(in)),
                    istreambuf_iterator<char>());
    }

    auto advance = [&]() {
      if (pos >= source.size())
        return;
      if (source[pos] == '\n') {
        ++line;
        column = 1;
      } else {
        ++column;
      }
      ++pos;
    };

    // пропускаем пробелы, переводы строк и комментарии
    while (pos < source.size()) {
      if (isspace(static_cast<unsigned char>(source[pos]))) {
        advance();
        continue;
      }
      if (source[pos] == '/' && pos + 1 < source.size()) {
        if (source[pos + 1] == '/') {
          // однострочный комментарий
          while (pos < source.size() && source[pos] != '\n')
            advance();
          continue;
        }
        if (source[pos + 1] == '*') {
          // многострочный комментарий
          advance();
          advance();
          while (pos + 1 < source.size() &&
                 !(source[pos] == '*' && source[pos + 1] == '/')) {
            advance();
          }
          if (pos + 1 < source.size()) {
            advance();
            advance();
          }
          continue;
        }
      }
      break;
    }
    if (pos >= source.size())
      return {};

    int start_line = line;
    int start_column = column;
    char c = source[pos];

    // идентификаторы и ключевые слова
    if (isalpha(static_cast<unsigned char>(c)) || c == '_' || c == '#') {
      string word;

      while (pos < source.size() && is_id_char(source[pos])) {
        word += source[pos];
        advance();
      }
      Token tok;
      tok.value = word;
      tok.type = is_keyword(root, word) ? Keyword : Identifier;
      tok.line = start_line;
      tok.column = start_column;
      return tok;
    }

    // числа
    if (isdigit(static_cast<unsigned char>(c))) {
      string num;
      while (pos < source.size() &&
             isdigit(static_cast<unsigned char>(source[pos]))) {
        num += source[pos];
        advance();
      }
      Token tok;
      tok.value = num;
      tok.type = Number;
      tok.line = start_line;
      tok.column = start_column;
      return tok;
    }

    // строковые литералы
    if (c == '"') {
      string lit;
      lit += source[pos]; // открывающая кавычка
      advance();
      while (pos < source.size() && source[pos] != '"') {
        if (source[pos] == '\\' &&
            pos + 1 < source.size()) { // простая поддержка escape
          lit += source[pos];
          advance();
        }
        lit += source[pos];
        advance();
      }
      if (pos < source.size()) {
        lit += source[pos]; // закрывающая кавычка
        advance();
      }
      Token tok;
      tok.value = lit;
      tok.type = String;
      tok.line = start_line;
      tok.column = start_column;
      return tok;
    }

    // символьные литералы
    if (c == '\'') {
      string lit;
      lit += source[pos];
      advance();
      while (pos < source.size() && source[pos] != '\'') {
        lit += source[pos];
        advance();
      }
      if (pos < source.size()) {
        lit += source[pos]; // закрывающая кавычка
        advance();
      }
      Token tok;
      tok.value = lit;
      tok.type = Char;
      tok.line = start_line;
      tok.column = start_column;
      return tok;
    }

    // операторы двусимвольные
    vector<string> two = {"==", "!=", "<=", ">=", "++", "--", "+=", "-=", "*=",
                          "/=", "%=", "|=", "&=", "^=", ">>", "<<", "||", "&&"};
    if (pos + 1 < source.size()) {
      string cand = source.substr(pos, 2);
      if (find(two.begin(), two.end(), cand) != two.end()) {
        advance();
        advance();
        Token tok;
        tok.value = cand;
        tok.type = Operator;
        tok.line = start_line;
        tok.column = start_column;
        return tok;
      }
    }

    // операторы односимвольные
    string one = "+-*/=<>(){};:,.%^&|![]?";
    if (one.find(c) != string::npos) {
      advance();
      Token tok;
      tok.value = string(1, c);
      tok.type = Operator;
      tok.line = start_line;
      tok.column = start_column;
      return tok;
    }

    // неизвестный символ
    advance();
    Token tok;
    tok.value = string(1, c);
    tok.type = Unknown;
    tok.line = start_line;
    tok.column = start_column;
    return tok;
  }
};
