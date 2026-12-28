#include "session.hpp"
int main() {
    Session editor;
    return editor.apply({64}) && editor.verify() ? 0 : 1;
}
