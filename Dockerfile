
FROM ubuntu:24.04

RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    make \
    g++ \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY . .

# Compile your C++ application
RUN make

# Vercel HTTP container port
ENV PORT=80
EXPOSE 80

# Replace this with your actual compiled executable
CMD ["./server"]
