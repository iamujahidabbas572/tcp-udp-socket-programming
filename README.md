# C Socket Programming: TCP & UDP

This repository contains client-server implementations using both TCP and UDP protocols. It was developed as part of a Computer Networks assignment to demonstrate fundamental socket programming concepts in C.

## Project Structure

- **`tcp/`**: Contains the source code for the TCP server and client implementation.
  - `server.c`: The TCP server that listens for incoming client connections.
  - `client.c`: The TCP client that connects to the server and exchanges messages.
- **`udp/`**: Contains the source code for the UDP server and client implementation.
  - `server.c`: The UDP server that listens for datagrams from clients.
  - `client.c`: The UDP client that sends datagrams to the server.
- **`22I1914_talhaKayni-REPORT-DS-B.docx`**: The assignment report documenting the implementation, challenges, and testing of the sockets.

## Prerequisites

- GCC compiler (or any standard C compiler)
- A POSIX-compliant environment (Linux, macOS, or WSL for Windows)

## Compilation and Execution

### TCP Implementation

1. Navigate to the `tcp` directory:
   ```bash
   cd tcp
   ```
2. Compile the server and client:
   ```bash
   gcc server.c -o tcp_server
   gcc client.c -o tcp_client
   ```
3. Run the server first:
   ```bash
   ./tcp_server
   ```
4. In a separate terminal, run the client:
   ```bash
   ./tcp_client
   ```

### UDP Implementation

1. Navigate to the `udp` directory:
   ```bash
   cd udp
   ```
2. Compile the server and client:
   ```bash
   gcc server.c -o udp_server
   gcc client.c -o udp_client
   ```
3. Run the server first:
   ```bash
   ./udp_server
   ```
4. In a separate terminal, run the client:
   ```bash
   ./udp_client
   ```

## Author
- Mujahid Abbas (22I-1969)
