omabook_test_runs_omabook(${suite})
omabook_test_has_a_passwd(${suite})
# The hub's image's login, which the suite runs.
target_compile_definitions(${suite} PRIVATE OMABOOK_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
