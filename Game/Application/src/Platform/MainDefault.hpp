#pragma once

#include <BatchWorkerPool.hpp>
#include <SFML/Graphics/RHI/Device.hpp>

#define LUDORK_DEFINE_MAIN()                                     \
    int main(int argc, char** argv) {                            \
        ludork::standard::BatchWorkerPool hostWorkers;           \
        const int result = ludork::application::run(argc, argv); \
        ludork::standard::BatchWorkerPool::shutdown();           \
        sf::rhi::shutdownDevice();                               \
        return result;                                           \
    }
