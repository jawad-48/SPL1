#include "continuous_cli.h"
#include <iostream>

int main(int argc,char** argv) {
    return baseline::runContinuousCli({argv+1,argv+argc},std::cin,std::cout,std::cerr);
}
