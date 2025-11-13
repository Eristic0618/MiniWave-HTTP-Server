bin=httpserver
cgi=cgi_runner
cc=g++
LF_FLAGS=-std=c++11 -lpthread
curr=$(shell pwd)
src=main.cc

ALL:$(bin) $(cgi)
.PHONY:ALL

$(bin):$(src)
	$(cc) -o $@ $^ $(LF_FLAGS)

$(cgi):cgi/cgi.cc
	$(cc) -o $@ $^ -std=c++11

.PHONY:clean
clean:
	rm -f $(bin) $(cgi)
	rm -rf output

.PHONY:output
output:
	mkdir -p output 
	cp $(bin) output
	cp -rf wwwroot output
	cp $(cgi) output/wwwroot
