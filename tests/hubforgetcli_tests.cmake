# The owner's computer runs this build's omabook, against a stand-in for the hub's sshd (tests/hubreal.h).
omabook_test_runs_omabook(${suite})
omabook_test_has_a_passwd(${suite})
