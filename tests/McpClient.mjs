import assert from "node:assert/strict";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";

const client = new Client({name: "AMStudioTest", version: "1.0"});
const transport = new StdioClientTransport({command: process.argv[2], args: ["--mcp"]});
const call = async (name, args = {}) => {
    const result = await client.callTool({name, arguments: args});
    assert(!result.isError, result.content[0].text);
    return result.structuredContent;
};

try {
    await client.connect(transport);
    await client.ping();
    assert.equal((await client.listTools()).tools.length, 6);
    const {resources} = await client.listResources();
    const {contents} = await client.readResource({uri: resources[0].uri});
    const edit = JSON.parse(contents[0].text.split("```json")[1].split("```")[0]);
    const before = await call("get_project");
    assert.equal(before.clipCount, 0);
    edit.revision = before.revision;
    const result = await call("apply_music", edit);
    assert(result.changed);
    assert.equal((await call("get_project")).clipCount, 6);
    assert.equal((await call("get_pattern", {pattern: 2, channel: 5})).noteCount, 4);
    assert((await client.callTool({name: "apply_music", arguments: edit})).isError);
    await call("audition_note", {channel: 5, pitch: 64});
    await call("show_editor", {editor: "song"});
    assert((await call("transport", {action: "play"})).transport.playing);
    assert(!(await call("transport", {action: "stop"})).transport.playing);
} finally {
    await client.close();
}
