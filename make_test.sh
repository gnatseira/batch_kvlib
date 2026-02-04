#g++ test.cc -L. -lkvssd -L/root/gnatseira/liburing/src -luring
#g++ test.cc -L/root/gnatseira/batch_kvlib -lkvssd -L/root/gnatseira/liburing/src -luring -Wl,-rpath=/root/gnatseira/batch_kvlib
g++ test.cc -I/usr/include -L/root/gnatseira/batch_kvlib -lkvssd -L/usr/lib -luring -Wl,-rpath=/root/gnatseira/batch_kvlib
