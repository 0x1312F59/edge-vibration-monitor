# Builds the simulator from the shared analysis core and streams its output to MQTT.
FROM alpine:3.22 AS build
RUN apk add --no-cache g++ make
WORKDIR /src
COPY lib/vibration/src lib/vibration/src
COPY tools/simulator tools/simulator
RUN make -C tools/simulator -s

FROM alpine:3.22
RUN apk add --no-cache mosquitto-clients libstdc++
COPY --from=build /src/tools/simulator/simulator /usr/local/bin/simulator
COPY tools/simulator/publish.sh /usr/local/bin/publish.sh
ENTRYPOINT ["/usr/local/bin/publish.sh"]
