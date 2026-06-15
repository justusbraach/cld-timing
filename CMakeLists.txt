cmake_minimum_required(VERSION 3.23)
project(CLDTiming CXX)

find_package(Gaudi REQUIRED)
find_package(k4FWCore REQUIRED)
find_package(EDM4HEP REQUIRED)
find_package(ROOT REQUIRED COMPONENTS Core Tree)

gaudi_add_module(CLDTimingPlugin
  SOURCES
    src/TrackTimingNtupler.cpp
    src/TrackTimeUtils.cpp
  LINK
    Gaudi::GaudiKernel
    k4FWCore::k4FWCore
    EDM4HEP::edm4hep
    ROOT::Core
    ROOT::Tree
)

target_include_directories(CLDTimingPlugin PRIVATE include)
install(TARGETS CLDTimingPlugin DESTINATION lib)
