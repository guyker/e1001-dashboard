#include "dashboard.hpp"

#include <fstream>
#include <iostream>

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: program <output.pbm>\n";
        return 1;
    }

    dashboard::Frame frame;
    dashboard::render(dashboard::kSampleData, frame);
    std::ofstream output(argv[1], std::ios::binary);
    output << "P4\n" << dashboard::kWidth << ' ' << dashboard::kHeight << '\n';
    output.write(reinterpret_cast<const char*>(frame.data()), frame.size());
    output.close();
    if (!output) {
        std::cerr << "Could not write preview: " << argv[1] << '\n';
        return 1;
    }
}
