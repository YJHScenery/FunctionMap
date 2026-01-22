#include <iostream>
#include <string>
#include <any>
#include <vector>
#include "function_map.h"

int main()
{
    FunctionMap<std::string> fm;

    // 插入通用可调用对象（无需显式签名）
    fm.insert_generic("add", [](int a, int b) { return a + b; });
    fm.insert_generic("print", [](const std::string& s) { std::cout << "print: " << s << '\n'; });
    fm.insert_generic("nop", []() { /* do nothing */ });

    // 通过通用调用器调用 —— 参数用 std::vector<std::any> 传递，结果为 std::any
    auto inv_add = fm.at_generic("add");
    std::any res = inv_add(std::vector<std::any>{3, 4});
    int sum = std::any_cast<int>(res);
    std::cout << "sum = " << sum << '\n';

    auto inv_print = fm.at_generic("print");
    inv_print(std::vector<std::any>{std::string("hello generic")}); // void 返回，返回值为 empty any

    auto inv_nop = fm.at_generic("nop");
    std::any r = inv_nop(std::vector<std::any>{}); // no args

    // find_generic 非抛出版本
    if (auto p = fm.find_generic("add")) {
        int s2 = std::any_cast<int>((*p)(std::vector<std::any>{10, 20}));
        std::cout << "sum2 = " << s2 << '\n';
    }

    return 0;
}