#g++ -fPIC -shared -o libkvssd.so kvssd_batch_api.cc
g++ -fPIC -shared -I/usr/include -o libkvssd.so kvssd_batch_api.cc -L/usr/lib -luring
