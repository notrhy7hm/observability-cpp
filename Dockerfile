FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ cmake make pkg-config libmicrohttpd-dev libjsoncpp-dev libcurl4-openssl-dev uuid-dev
WORKDIR /src
COPY CMakeLists.txt ./
COPY src src
COPY examples examples
COPY tools tools
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF && cmake --build build -j2

FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    libmicrohttpd12 libjsoncpp25 libcurl4 libuuid1 ca-certificates && rm -rf /var/lib/apt/lists/*
COPY --from=build /src/build/observability /usr/local/bin/
COPY --from=build /src/build/logging_sample /usr/local/bin/
USER 65534
EXPOSE 3000
CMD ["observability"]
