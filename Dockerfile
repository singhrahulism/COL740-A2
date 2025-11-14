FROM ubuntu:22.04

RUN apt-get update && apt-get install -y \
    git \
    g++ \
    make \
    doxygen \
    graphviz \
    cloc \
    python3-pip \
    bash \
    && pip3 install lizard \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY . .

RUN chmod +x analyze.sh

ENTRYPOINT ["./analyze.sh"]
