add_executable(test_message_queue test_message_queue.cpp)
target_link_libraries(test_message_queue PRIVATE thex_ipc)
add_test(NAME message_queue COMMAND test_message_queue)

add_executable(test_router test_router.cpp)
target_link_libraries(test_router PRIVATE thex_ipc)
add_test(NAME router COMMAND test_router)

add_executable(test_service test_service.cpp)
target_link_libraries(test_service PRIVATE thex_core)
add_test(NAME service COMMAND test_service)

add_executable(test_proc_parser test_proc_parser.cpp)
target_link_libraries(test_proc_parser PRIVATE thex_hardware)
add_test(NAME proc_parser COMMAND test_proc_parser)

add_executable(test_cache_simulator test_cache_simulator.cpp)
target_link_libraries(test_cache_simulator PRIVATE thex_simulation)
add_test(NAME cache_simulator COMMAND test_cache_simulator)

add_executable(test_gateway test_gateway.cpp)
target_link_libraries(test_gateway PRIVATE thex_hardware thex_simulation)
add_test(NAME gateway COMMAND test_gateway)

add_executable(test_mcp_server test_mcp_server.cpp)
target_link_libraries(test_mcp_server PRIVATE thex_mcp thex_hardware thex_simulation)
add_test(NAME mcp_server COMMAND test_mcp_server)
