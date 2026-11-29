# Multi-Client Chat Application
## 1. System Architecture Overview
This assignment implements a distributed multi-client chat system consisting of three major components:
### 1.1 Chat Server
The Chat Server handles all client communication and message routing. Three concurrency models are implemented:
1. **Process-Based Server (fork_server)**
   * Creates a new process for each client using `fork()`.
   * Provides process-level isolation.
   * Higher memory usage due to process duplication.
2. **Thread-Based Server (thread_server)**
   * Creates a new thread per client using `pthreads`.
   * More memory efficient than fork.
   * Requires synchronization for shared data structures.
3. **Non-Blocking Server (select_server)**
   * Uses `select()` for I/O multiplexing.
   * Single process handles multiple clients.
   * More scalable and memory efficient.
The Chat Server supports:
* User authentication (username/password)
* Broadcast messaging
* Private messaging
* Active user list maintenance
* Graceful client disconnection handling

### 1.2 Discovery Server
The Discovery Server acts as a DNS-like service.
Responsibilities:
* Register users with credentials and port number.
* Map username → IP address + port.
* Provide lookup functionality to clients.
This enables dynamic service discovery instead of hardcoding server details.

### 1.3 Chat Client
The Chat Client provides a CLI interface for users.
Features:
* Register with Discovery Server.
* Login using username/password.
* Send broadcast messages.
* Send private messages.
* Request online user list.
* logout.

## 2. Protocol Specification
The system uses a custom application-layer protocol over TCP.
### 2.1 Transport Layer
* Protocol: TCP
* Reliable, connection-oriented communication.
### 2.2 Message Framing
Messages are newline-terminated to handle variable-length data.
Each command follows a structured format.
## THREAD SERVER (Process-per-client using pthreads / Winsock)
1. Registration
Client Command:
\register <username> <password>
Server Responses:
* Registration successful. Now login.
* Username already exists.
* Registration error.
2. Login
Client Command:
\login <username> <password>
Server Responses:
* Login successful!
* Incorrect password.
* User not found.
* Please login or register first.
After successful login:
* User is marked as logged in
* Username stored in global client array
3. Broadcast Message
Client sends: <any normal text message>
Server forwards to all logged-in clients: <username>: <message>
Example:
Alice: Hello everyone
4. Private Message
Client sends:
@client <client_id> <message>
Example:
@client 2 Hello
Server forwards:
(Private) <sender_username>: <message>
Note:
* Private messaging uses client ID
* Client ID is assigned at connection time
  (Example: "Your ID is Client 2")
5. Active Users
Client Command:
\active
Server Response:
Active Users: <username1> <username2>
6. Disconnect
Client closes connection.
Server:
* Removes client from array
* Frees allocated memory
* Closes socket
## SELECT SERVER (Non-blocking using select())
1. Initial Menu
Server sends:
1.Login
2.Register
Choice:
2. Registration
Client selects:
2
Server prompts:
Username:
Password:
Server Responses:
* Registered successfully
* Username exists
3. Login
Server prompts:
Username:
Password:
Server Responses:
* Invalid credentials
* User already logged in
* Server full
* (On success) user is added to active clients list
4. Broadcast Message
Client sends: <any message>
Server forwards: <username>: <message>
Example:
Bob: Hi
5. Private Message
Client sends:
@<target_username> <message>
Example:
@Alice Hello
Server forwards:
[Private from <sender>]: <message>
If user not found:
User not found or not active
6. Active Users
Client sends:
/activ
Server responds:
Active users: <username1> <username2>

7. Exit
Client sends:
Bye
Server:
* Removes client from active list
* Broadcasts: <username> left the chat
## FORk SERVER (Process-per-client using fork + FIFO)
1. Initial Menu
Server sends:
1.Login
2.Register
Choice:
2. Registration / Login
Server prompts:
Username:
Password:
Responses:
* Invalid login
* User already exists
* Login successful!
3. Broadcast Message
Client sends: <any message>
Server broadcasts using FIFOs: <username>: <message>
4. Private Message
Client sends:
@<target_username> <message>
Server writes to target user FIFO:
[Private from <sender>]: <message>
5. Active Users
Client sends:
/active
Server responds:
--- Active Users --- <username1> <username2>
6. Exit
Client sends:
/exit
Server:
* Removes user from active database
* Deletes FIFO
* Broadcasts:
  [Server]: <username> left the chat

## 3. Compilation Instructions

All compilation should be done in a Linux/WSL environment.
### Compile Chat Servers


gcc chat_server_fork.c -o fork_server -lpthread
x86_64-w64-mingw32-gcc chat_server_thread.c -o thread_server.exe -lws2_32
gcc chat_server_select.c -o select_server

### Compile Discovery Server
gcc discovery_server.c -o discovery__server

### Compile Chat Client

gcc chat_client.c -o chat_client
## 4. Execution Instructions
### Step 1: Start Discovery Server

./discoveryServer

### Step 2: Start Chat Server (choose one)
./fork_server
or
./thread_server
or
./select_server

### Step 3: Start Clients (in separate terminals)
./chatClient
## 5. Testing Guide

### 5.1 Basic Functional Testing

1. Start Discovery Server.
2. Start one Chat Server.
3. Open multiple client terminals.
4. Register users.
5. Login from different clients.
6. Test:

   * Broadcast messages
   * Private messages
   * LIST command
   * Logout
### 5.2 Concurrency Testing
* Open 10+ clients simultaneously.
* Verify all clients can:

  * Login successfully.
  * Send and receive messages without blocking.
### 5.3 Error Handling Tests
Test the following cases:
* Invalid login credentials.
* Sending private message to offline user.
* Duplicate login attempt.
* Abrupt client termination.
### 5.4 Performance Testing
Run multiple clients simultaneously and observe:
* Server CPU usage.
* Memory usage.
* Response time.
Compare behavior across:
* fork_server
* thread_server
* select_server