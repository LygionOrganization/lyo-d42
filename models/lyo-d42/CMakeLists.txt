cmake_minimum_required(VERSION 3.8)
project(lyo_d42_description)
find_package(ament_cmake REQUIRED)
install(DIRECTORY meshes urdf DESTINATION share/${PROJECT_NAME})
install(FILES LICENSE-CC-BY-4.0.txt ATTRIBUTION.md README.md README.zh-CN.md model.json
        DESTINATION share/${PROJECT_NAME})
ament_package()
