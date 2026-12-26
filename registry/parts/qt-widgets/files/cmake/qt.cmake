# Qt 6 Widgets for the library, the program and the tests; Qt Test for the tests' helper. moc, uic and rcc run by themselves (Q_OBJECT classes in headers).
find_package(Qt6 REQUIRED COMPONENTS Widgets Test)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
list(APPEND PROJECT_LIBRARIES Qt6::Widgets)
list(APPEND TEST_LIBRARIES Qt6::Test)
