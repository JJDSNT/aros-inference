"""Disconnect current test clients and continue relaying new connections.

Arguments are a new local UNIX socket, the existing Pulse UNIX socket,
and a sentinel path to create after streams have started. Disable Pulse
client shared memory for this test. The proxy only relays stream bytes.
"""
import asyncio
from pathlib import Path
import sys

async def forward(reader, writer):
    while data := await reader.read(65536):
        writer.write(data)
        await writer.drain()

async def run(front, target, marker):
    clients = set()

    async def client(reader, writer):
        peer = None
        jobs = []
        clients.add(writer)
        try:
            upstream, peer = await asyncio.open_unix_connection(target)
            clients.add(peer)
            jobs = [asyncio.create_task(forward(reader, peer)),
                    asyncio.create_task(forward(upstream, writer))]
            await asyncio.wait(jobs, return_when=asyncio.FIRST_COMPLETED)
        except ConnectionError:
            pass
        finally:
            for job in jobs:
                job.cancel()
            await asyncio.gather(*jobs, return_exceptions=True)
            for endpoint in (writer, peer):
                if endpoint:
                    clients.discard(endpoint)
                    endpoint.close()

    server = await asyncio.start_unix_server(client, path=front)
    print("ready", flush=True)
    async with server:
        while not Path(marker).exists():
            await asyncio.sleep(0.01)
        print("disconnecting established transports", len(clients) // 2, flush=True)
        for endpoint in list(clients):
            endpoint.transport.abort()
        await server.serve_forever()

asyncio.run(run(*sys.argv[1:]))
