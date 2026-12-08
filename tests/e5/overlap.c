/* E5 cross-project consumer fixture. Reuse the pinned D3 and D4 test
 * policies and resource setup through their client code. */
#define main d3_fixture_main
#include "d3/client.c"
#undef main
/* The pinned historical fixture uses partial positional tool initializers. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include "d4/roundtrip.inc"
#pragma GCC diagnostic pop

static int overlap(struct AgentAsync *ctx, struct AgentMcp *mcp,
                   struct AgentCognitive *cog, struct AgentCognitiveBinding *binding,
                   struct Agent *agent, BOOL *permitted)
{
    struct AgentObservation remote = {1, 2};
    ULONG mcp_id = 0, cog_id = 0;
    struct AgentAsyncResult mcp_result, cognitive;
    double input = 1, rates[3] = {0};
    struct AgentCognitiveRequest request = {
        .observation = {1, 1}, .inputs = &input, .input_count = 1, .ticks = 4
    };
    struct AgentCognitiveResult output = {.data = rates, .capacity = sizeof rates};
    ULONG wake = AgentAsyncSignal(ctx) | AgentMcpSignal(mcp);
    CHECK(wake && !*permitted);
    CHECK(AgentAsyncSubmit(agent, &remote, &mcp_id) == AGENT_DENIED && !mcp_id);
    *permitted = TRUE;
    CHECK(AgentAsyncSubmit(agent, &remote, &mcp_id) == AGENT_PENDING);
    CHECK(AgentMcpPump(mcp) == AGENT_OK);
    /* Separate processes and a 5s server tool. The server log is the
     * independent send oracle. Keep the owner available during the wait. */
    Delay(25);
    CHECK(AgentAsyncInspect(ctx, mcp_id, &mcp_result) == AGENT_OK &&
          mcp_result.outcome == AGENT_PENDING && !mcp_result.quiescent);
    CHECK(AgentCogSubmit(binding, &request, &cog_id) == AGENT_PENDING && cog_id != mcp_id);
    for (;;) {
        LONG rc = AgentMcpPump(mcp);
        CHECK(rc == AGENT_OK || rc == AGENT_MORE);
        CHECK(AgentAsyncInspect(ctx, mcp_id, &mcp_result) == AGENT_OK &&
              mcp_result.outcome == AGENT_PENDING && !mcp_result.quiescent);
        CHECK(AgentAsyncInspect(ctx, cog_id, &cognitive) == AGENT_OK);
        if (cognitive.quiescent) break;
        if (rc == AGENT_OK) Wait(wake);
    }
    CHECK(cognitive.outcome == AGENT_APPLIED && cognitive.effect == AGENT_EFFECT_APPLIED);
    CHECK(AgentCogRead(cog, cog_id, &output) == AGENT_OK &&
          output.native_status == INF_OK && output.bytes == sizeof rates &&
          (output.native_flags & INF_ASYNC_EFFECTS_COMMITTED) && rates[2] > 0);
    printf("E5 overlap cognitive=%lu mcp=%lu rates=%.17g,%.17g,%.17g mcp=pending\n",
           (unsigned long)cog_id, (unsigned long)mcp_id, rates[0], rates[1], rates[2]);
    CHECK(AgentCogRelease(cog, cog_id) == AGENT_OK);
    CHECK(AgentAsyncCancel(ctx, mcp_id) == AGENT_OK);
    CHECK(AgentAsyncInspect(ctx, mcp_id, &mcp_result) == AGENT_OK &&
          mcp_result.outcome == AGENT_CANCELLED && !mcp_result.quiescent);
    for (;;) {
        LONG rc = AgentMcpPump(mcp);
        CHECK(rc == AGENT_OK || rc == AGENT_MORE);
        CHECK(AgentAsyncInspect(ctx, mcp_id, &mcp_result) == AGENT_OK);
        if (mcp_result.quiescent) break;
        if (rc == AGENT_OK) Wait(wake);
    }
    CHECK(mcp_result.outcome == AGENT_CANCELLED && mcp_result.effect == AGENT_EFFECT_UNKNOWN);
    CHECK(AgentAsyncRelease(ctx, mcp_id) == AGENT_OK);
    puts("E5 overlap passed: cognitive commit preceded MCP terminal; MCP drained with unknown effect");
    return 0;
}

static int run_overlap(void)
{
    struct AgentAsyncLimits limits = {2, 2, 2, 0, 0, 0};
    struct AgentAsync *ctx;
    struct AgentCognitive *cog;
    struct AgentCognitiveBinding *binding;
    struct Policy policy = {.permitted = TRUE, .reward = TRUE};
    struct AgentCognitivePolicy cognition = make_policy(&policy);
    struct AgentCognitiveModel model = {.mode = AGENT_COG_TEMPORAL};
    struct Agent *agent;
    BOOL permitted = FALSE;
    const struct AgentConfig remote_cfg = {.objective = AGENT_MAINTENANCE, .capability = 1,
        .decide = mcp_proposal, .validate = mcp_validate, .authorize = mcp_allow,
        .capability_context = &permitted};
    struct TagItem peer[] = {
        {MCPC_Port, 8767}, {MCPC_Era, MCPC_ERA_MODERN}, {MCPC_TimeoutMs, 8000},
        {MCPC_Request, 2048}, {MCPC_Answer, 8192}, {MCPC_List, 8192},
        {MCPC_Nodes, 256}, {MCPC_ListNodes, 256}, {TAG_DONE, 0}
    };
    CHECK(AgentAsyncOpen(&limits, &ctx) == AGENT_OK);
    CHECK((model.artifact = artifact(&model.artifact_bytes)));
    LONG open = AgentCogOpen(ctx, &model, &cog);
    free((void *)model.artifact);
    CHECK(open == AGENT_OK && AgentCogBind(cog, &cognition, &binding) == AGENT_OK);
    struct AgentMcp *mcp = AgentMcpOpen(ctx, peer, mcp_route, mcp_result, NULL);
    CHECK(mcp && AgentAsyncCreate(ctx, AgentMcpPort(mcp), &remote_cfg, 1, &agent) == AGENT_OK);
    CHECK(!overlap(ctx, mcp, cog, binding, agent, &permitted));
    CHECK(AgentAsyncEnd(agent, TRUE) == AGENT_OK);
    for (;;) {
        LONG rc = AgentMcpClose(mcp);
        if (rc == AGENT_OK) break;
        CHECK(rc == AGENT_BUSY);
        Wait(AgentMcpSignal(mcp));
    }
    CHECK(AgentCogUnbind(binding) == AGENT_OK && AgentCogClose(cog) == AGENT_OK);
    CHECK(AgentAsyncClose(ctx) == AGENT_OK);
    return 0;
}

int main(void)
{
    AgentsBase = OpenLibrary((CONST_STRPTR)"agents.library", 4);
    CHECK(AgentsBase);
    CHECK(!run_overlap());
    RemLibrary(AgentsBase);
    CloseLibrary(AgentsBase);
    CHECK(!listed((CONST_STRPTR)"agents.library"));
    puts("E5 OVERLAP COMPLETE");
    return 0;
}
