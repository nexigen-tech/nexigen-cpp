// @scenario canopen/decoders#Decode tests run without a viewer
// Entry point for the headless CANopen decode suite.
#include <cstdio>

namespace nexigen::canopen::decode::test {

int run_decode_tests();
int run_decode_edge_tests();
int run_decode_golden_tests();

} // namespace nexigen::canopen::decode::test

int main() {
    namespace dtest = nexigen::canopen::decode::test;
    const int decode = dtest::run_decode_tests();
    const int edges = dtest::run_decode_edge_tests();
    const int golden = dtest::run_decode_golden_tests();
    if (decode != 0 || edges != 0 || golden != 0) {
        std::fprintf(stderr, "canopen decode suite failed\n");
        return 1;
    }
    std::printf("canopen decode suite: all checks passed\n");
    return 0;
}
