cmake_minimum_required(VERSION 3.25)
project(nexigen_version_check LANGUAGES CXX)

# Scenario packaging#Incompatible version is rejected: the installed package is
# 0.1.x, so asking for 0.2 in the same major line must fail configuration.
find_package(nexigen 0.2 CONFIG REQUIRED)
