// Names an LED the connected machine cannot light yet, since it started with fewer on that chain.
import { CHAINS } from "../../../../model/config";
import { liveLeds } from "../../live-lights";

export function PastTheChain({ chain, last }: { chain: string; last: number }) {
  const there = liveLeds.value[(CHAINS as readonly string[]).indexOf(chain)];
  if (there === undefined || last < there) return null;
  return (
    <p class="current-dimmed" data-testid="past-the-chain">
      The machine holds {there} LEDs on chain {chain} until it starts with this config
    </p>
  );
}
