add_executable(http_tests http_test.cpp)
target_link_libraries(http_tests PRIVATE service logging_demo)
add_test(NAME http COMMAND http_tests)
add_test(NAME original_logger COMMAND http_tests)
set(local_env "USE_TELEGRAM_LOGGER=false;USE_EMAIL_LOGGER=false;APPLICATIONINSIGHTS_CONNECTION_STRING=")
set_tests_properties(http PROPERTIES ENVIRONMENT "USE_CUSTOM_LOGGER=true;${local_env}")
set_tests_properties(original_logger PROPERTIES ENVIRONMENT "USE_CUSTOM_LOGGER=false;${local_env}")
set_tests_properties(http original_logger PROPERTIES TIMEOUT 15)

add_executable(delivery_tests delivery_test.cpp)
target_link_libraries(delivery_tests PRIVATE service)
add_test(NAME delivery COMMAND delivery_tests)
set_tests_properties(delivery PROPERTIES ENVIRONMENT
    "USE_TELEGRAM_LOGGER=true;TELEGRAM_BOT_TOKEN=test;TELEGRAM_CHAT_ID=123;APPLICATIONINSIGHTS_CONNECTION_STRING=InstrumentationKey=test-key\;IngestionEndpoint=https://example.invalid/")
