// Asks the drivers of laptops with two graphics chips to run the game on the fast one. NVIDIA and AMD look for these names
// among the exports of the program.
extern "C" {
__declspec(dllexport) extern const unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) extern const int AmdPowerXpressRequestHighPerformance = 1;
}
