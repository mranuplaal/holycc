#include "test_framework.hpp"

int run_lexer_tests();
int run_parser_tests();

int main() {
    run_lexer_tests();
    run_parser_tests();
    return testfw::summary();
}
