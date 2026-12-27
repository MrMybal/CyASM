// cyasm_tests [group]: one group, or all.
#include "TestTools.h"
#include <cstdio>
#include <exception>
int main(int count, char** arguments) {
    const std::string wanted = count > 1 ? arguments[1] : "";
    const struct {
        const char* name;
        void (*run)();
    } groups[]{{"file", cyasmtest::fileTests},
               {"damaged", cyasmtest::damagedFileTests},
               {"forged", cyasmtest::forgedFileTests},
               {"instrument", cyasmtest::instrumentTests},
               {"clicks", cyasmtest::instrumentClickTests},
               {"blocks", cyasmtest::instrumentBlockTests},
               {"models", cyasmtest::instrumentModelTests}};
    bool ran = false;
    for (const auto& group : groups) {
        if (!wanted.empty() && wanted != group.name)
            continue;
        ran = true;
        try {
            group.run();
            std::printf("PASS %s\n", group.name);
        } catch (const std::exception& error) {
            std::printf("FAIL %s: %s\n", group.name, error.what());
            return 1;
        }
    }
    return ran ? 0 : 2;
}
