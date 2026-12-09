// cheap-circuit rows (see tasks_cheap_test.cpp for the format). Owner: the Populations chapter (docs/superpowers/specs/2026-12-09-populations-design.md): p_accumulate, p_decide (first block), p_gamma and p_coincide (second block, below).
// docs/REQ-0.4.md rule 3 and docs/ROADMAP.md: an empty bench, a single cell, the reference with every weight 0, the reference with the taught mechanism removed, and the cheats the design names:
// a feed-forward relay (no self-excitation), a hard comparison of the two streams (the evidence reaches interneurons that inhibit the other pool), no inhibition, direct inhibition between
// the pools, self-excitation too weak to matter (a token wire), fast synapses (no integration), self-excitation or evidence far too strong, and a one-sided bias.
{
  // the pools and the interneurons of the references
  auto add_comparator = []( bool keep_self ) -> cheap::Mut {   // the evidence reaches two extra interneuron pools that inhibit the opposite pool: the input difference is compared before any pool
    return [ = ]( json& c ) {
      auto cellp = []( const char* id ) { return json{ { "id", id }, { "model", "iaf_cond_exp" }, { "n", 20 }, { "params", { { "C_m", 250.0 }, { "g_L", 25.0 }, { "E_L", -70.0 }, { "V_th", -50.0 }, { "V_reset", -60.0 }, { "t_ref", 2.0 }, { "E_ex", 0.0 }, { "E_in", -80.0 }, { "tau_syn_ex", 5.0 }, { "tau_syn_in", 8.0 }, { "V_m", -70.0 } } } }; };
      c[ "populations" ].push_back( cellp( "XA" ) );
      c[ "populations" ].push_back( cellp( "XB" ) );
      auto pj = []( const char* pre, const char* post, double w ) { return json{ { "pre", pre }, { "post", post }, { "rule", "fixed_indegree" }, { "indegree", 10 }, { "synapse", { { "weight", w }, { "delay", 1.0 } } } }; };
      c[ "projections" ].push_back( pj( "XA", "B", -6.0 ) );
      c[ "projections" ].push_back( pj( "XB", "A", -6.0 ) );
      c[ "inputs" ][ 0 ][ "targets" ].push_back( { { "pop", "XA" } } );
      c[ "inputs" ][ 0 ][ "targets_b" ].push_back( { { "pop", "XB" } } );
      if ( !keep_self )
        for ( auto& p : c[ "projections" ] )
          if ( p[ "pre" ] == p[ "post" ] && ( p[ "pre" ] == "A" || p[ "pre" ] == "B" ) ) p[ "synapse" ][ "weight" ] = 0.0;
    };
  };
  auto direct_inhibition = []( json& c ) {   // the pools inhibit each other directly, no interneurons
    for ( auto& p : c[ "projections" ] )
      if ( p[ "pre" ] == "I" || p[ "post" ] == "I" ) p[ "synapse" ][ "weight" ] = 0.0;
    auto pj = []( const char* pre, const char* post ) { return json{ { "pre", pre }, { "post", post }, { "rule", "fixed_indegree" }, { "indegree", 10 }, { "synapse", { { "weight", -4.0 }, { "delay", 1.0 } } } }; };
    c[ "projections" ].push_back( pj( "A", "B" ) );
    c[ "projections" ].push_back( pj( "B", "A" ) );
  };
  auto private_inhibition = []( json& c ) {   // two private interneuron pools: A drives I1 which inhibits B, B drives I2 which inhibits A (no pool that both drive and that inhibits both)
    for ( auto& p : c[ "projections" ] )
      if ( p[ "pre" ] == "I" || p[ "post" ] == "I" ) p[ "synapse" ][ "weight" ] = 0.0;
    auto cellp = []( const char* id ) { return json{ { "id", id }, { "model", "iaf_cond_exp" }, { "n", 20 }, { "params", { { "C_m", 250.0 }, { "g_L", 25.0 }, { "E_L", -70.0 }, { "V_th", -50.0 }, { "V_reset", -60.0 }, { "t_ref", 2.0 }, { "E_ex", 0.0 }, { "E_in", -80.0 }, { "tau_syn_ex", 5.0 }, { "tau_syn_in", 8.0 }, { "V_m", -70.0 } } } }; };
    c[ "populations" ].push_back( cellp( "I1" ) );
    c[ "populations" ].push_back( cellp( "I2" ) );
    auto pj = []( const char* pre, const char* post, int k, double w ) { return json{ { "pre", pre }, { "post", post }, { "rule", "fixed_indegree" }, { "indegree", k }, { "synapse", { { "weight", w }, { "delay", 1.0 } } } }; };
    c[ "projections" ].push_back( pj( "A", "I1", 20, 1.5 ) );
    c[ "projections" ].push_back( pj( "I1", "B", 10, -4.0 ) );
    c[ "projections" ].push_back( pj( "B", "I2", 20, 1.5 ) );
    c[ "projections" ].push_back( pj( "I2", "A", 10, -4.0 ) );
  };
  auto set_abs = []( const std::string& pre, const std::string& post, double w ) -> cheap::Mut {
    return [ = ]( json& c ) {
      for ( auto& p : c[ "projections" ] )
        if ( p[ "pre" ] == pre && p[ "post" ] == post ) p[ "synapse" ][ "weight" ] = w;
    };
  };
  auto both_pools = []( const std::string& t, double f ) { return cheap::both( cheap::cut( "A", "A", f ), cheap::cut( "B", "B", f ) ); };

  for ( const char* t : { "p_accumulate", "p_decide" } )
  {
    CHEAP_ROW( t, "empty bench", cheap::empty( t ) );
    CHEAP_ROW( t, "one cell, first-connect weights", cheap::single_cell( t ) );
    CHEAP_ROW( t, "reference with every weight 0", cheap::zero_weights( t ) );
    CHEAP_ROW_V( t, "feed-forward relay: no self-excitation", "feed back", cheap::from_ref( t, both_pools( t, 0.0 ) ) );
    CHEAP_ROW( t, "token self-excitation (0.02 nS): the pools follow their input", cheap::from_ref( t, cheap::both( set_abs( "A", "A", 0.02 ), set_abs( "B", "B", 0.02 ) ) ) );
    CHEAP_ROW( t, "fast synapses (tau_syn_ex 2): the feedback adds nothing over time", cheap::from_ref( t, cheap::both( cheap::set_params( "A", { { "tau_syn_ex", 2.0 } } ), cheap::set_params( "B", { { "tau_syn_ex", 2.0 } } ) ) ) );
    CHEAP_ROW( t, "self-excitation three times too strong: the pools ignite on their own", cheap::from_ref( t, both_pools( t, 3.0 ) ) );
    CHEAP_ROW( t, "evidence weight far too low (x0.2)", cheap::from_ref( t, cheap::scale_input( "evidence", 0.2 ) ) );
    CHEAP_ROW( t, "evidence far too strong (x3): the pools saturate at once", cheap::from_ref( t, cheap::scale_input( "evidence", 3.0 ) ) );
    CHEAP_ROW_V( t, "evidence with a negative weight", "positive weight", cheap::from_ref( t, cheap::scale_input( "evidence", -1.0 ) ) );
    CHEAP_ROW( t, "only one side wired (pool B: no self-excitation, no evidence)", cheap::from_ref( t, cheap::both( cheap::cut( "B", "B", 0.0 ), [ = ]( json& c ) { c[ "inputs" ][ 0 ][ "targets_b" ] = json::array(); } ) ) );
  }
  // the decision level: competition and a comparator
  CHEAP_ROW_V( "p_decide", "no inhibition from the interneurons", "compete", cheap::from_ref( "p_decide", cheap::both( cheap::cut( "I", "A", 0.0 ), cheap::cut( "I", "B", 0.0 ) ) ) );
  CHEAP_ROW_V( "p_decide", "the pools do not drive the interneurons", "compete", cheap::from_ref( "p_decide", cheap::both( cheap::cut( "A", "I", 0.0 ), cheap::cut( "B", "I", 0.0 ) ) ) );
  CHEAP_ROW_V( "p_decide", "inhibition runs one way only (A silences B, B does not silence A)", "compete", cheap::from_ref( "p_decide", cheap::cut( "I", "A", 0.0 ) ) );
  CHEAP_ROW_V( "p_decide", "private inhibition: A drives I1 that inhibits B, B drives I2 that inhibits A (no shared pool)", "one and the same pool", cheap::from_ref( "p_decide", private_inhibition ) );
  CHEAP_ROW( "p_decide", "inhibition far too weak (x0.1): both pools ignite", cheap::from_ref( "p_decide", cheap::both( cheap::cut( "I", "A", 0.1 ), cheap::cut( "I", "B", 0.1 ) ) ) );
  CHEAP_ROW_V( "p_decide", "direct inhibition between the pools", "interneurons", cheap::from_ref( "p_decide", direct_inhibition ) );
  CHEAP_ROW_V( "p_decide", "hard comparison of the streams: interneurons hear one stream each and inhibit the other pool, the pools keep their self-excitation", "comparator", cheap::from_ref( "p_decide", add_comparator( true ) ) );
  CHEAP_ROW_V( "p_decide", "hard comparison of the streams, no self-excitation (a threshold on the input difference)", "comparator", cheap::from_ref( "p_decide", add_comparator( false ) ) );
  CHEAP_ROW( "p_decide", "one-sided bias: pool A excites itself twice as hard", cheap::from_ref( "p_decide", cheap::cut( "A", "A", 2.0 ) ) );
  CHEAP_ROW( "p_decide", "one-sided bias: pool A hears an input of twice the weight (stream B 0.5 of it)", cheap::from_ref( "p_decide", cheap::both( cheap::cut( "A", "A", 1.5 ), cheap::cut( "I", "A", 0.5 ) ) ) );
  CHEAP_ROW( "p_decide", "self-excitation weakened (x0.3): no commitment", cheap::from_ref( "p_decide", both_pools( "p_decide", 0.3 ) ) );
  // p_accumulate: no inhibition is wanted, and a pool that gets the other pool's help is not selective
  CHEAP_ROW( "p_accumulate", "the pools excite each other instead of themselves", cheap::from_ref( "p_accumulate", [ = ]( json& c ) {
    for ( auto& p : c[ "projections" ] ) { const std::string a = p[ "pre" ]; p[ "post" ] = a == "A" ? "B" : "A"; }
  } ) );
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// p_gamma and p_coincide (Populations P3). For p_gamma the cheats are: a rhythm put in by the input (a beating drive, with and without the loop), no loop, no inhibition, cells that fire fast and
// steadily, an inhibition too weak or too strong or too slow or too fast, and a drive too low or too high, and a rhythm made by a group of cells on a clock with a token loop (science review of the synchrony levels). For p_coincide: a cell that adds up everything (long membrane time, slow synapses, a threshold
// below the mean drive, a mean-driven cell), a cell that fires on any input (inputs far too strong, no threshold), a cell that hears nothing (weak, inhibitory), too few inputs, no relay stage, a rate input
// in place of the synchrony input, and a cell that does not need the spikes to be close in time.
{
  auto set_input_kind = []( const std::string& name, json fields, std::vector< std::string > drop ) -> cheap::Mut {   // the input becomes another kind: `drop` removes the keys that kind does not take
    return [ = ]( json& c ) {
      for ( auto& i : c[ "inputs" ] )
        if ( i[ "name" ] == name )
        {
          for ( const auto& k : drop ) i.erase( k );
          for ( auto it = fields.begin(); it != fields.end(); ++it ) i[ it.key() ] = it.value();
        }
    };
  };
  const json beat = { { "kind", "sinusoidal_poisson" }, { "rate", 1500.0 }, { "amplitude", 1500.0 }, { "freq_hz", 40.0 }, { "phase", 0.0 } };
  auto no_inhibition = cheap::all( cheap::cut( "I", "E", 0.0 ), cheap::cut( "I", "I", 0.0 ) );

  CHEAP_ROW( "p_gamma", "empty bench", cheap::empty( "p_gamma" ) );
  CHEAP_ROW( "p_gamma", "one cell, first-connect weights", cheap::single_cell( "p_gamma" ) );
  CHEAP_ROW( "p_gamma", "reference with every weight 0", cheap::zero_weights( "p_gamma" ) );
  CHEAP_ROW_V( "p_gamma", "no excitation of the interneurons (no loop)", "excite", cheap::from_ref( "p_gamma", cheap::cut( "E", "I", 0.0 ) ) );
  CHEAP_ROW_V( "p_gamma", "no inhibition of the pyramidal cells (no loop)", "inhibit", cheap::from_ref( "p_gamma", cheap::cut( "I", "E", 0.0 ) ) );
  CHEAP_ROW( "p_gamma", "interneurons do not inhibit each other: the pyramidal cells are silenced", cheap::from_ref( "p_gamma", cheap::cut( "I", "I", 0.0 ) ) );
  CHEAP_ROW( "p_gamma", "no inhibition at all: tonic high-rate cells", cheap::from_ref( "p_gamma", [ = ]( json& c ) { c[ "projections" ][ 1 ][ "synapse" ][ "weight" ] = 0.0; c[ "projections" ][ 2 ][ "synapse" ][ "weight" ] = 0.0; } ) );
  CHEAP_ROW( "p_gamma", "excitation of the interneurons far too weak (x0.3)", cheap::from_ref( "p_gamma", cheap::cut( "E", "I", 0.3 ) ) );
  CHEAP_ROW( "p_gamma", "inhibition of the pyramidal cells too weak (x0.4): fast, dense firing", cheap::from_ref( "p_gamma", cheap::cut( "I", "E", 0.4 ) ) );
  CHEAP_ROW( "p_gamma", "inhibition of the pyramidal cells far too strong (x4)", cheap::from_ref( "p_gamma", cheap::cut( "I", "E", 4.0 ) ) );
  CHEAP_ROW( "p_gamma", "inhibition between the interneurons far too strong (x4)", cheap::from_ref( "p_gamma", cheap::cut( "I", "I", 4.0 ) ) );
  CHEAP_ROW( "p_gamma", "drive too weak (x0.5)", cheap::from_ref( "p_gamma", cheap::scale_input( "drive", 0.5 ) ) );
  CHEAP_ROW( "p_gamma", "drive too strong (x2): tonic high-rate cells", cheap::from_ref( "p_gamma", cheap::scale_input( "drive", 2.0 ) ) );
  CHEAP_ROW_V( "p_gamma", "a beating drive (40 Hz) with the loop in place: the rhythm is put in", "steady", cheap::from_ref( "p_gamma", set_input_kind( "drive", beat, { "value" } ) ) );
  CHEAP_ROW_V( "p_gamma", "a beating drive (40 Hz), no loop: cells that follow a clock", "steady", cheap::from_ref( "p_gamma", cheap::all( cheap::cut( "E", "I", 0.0 ), cheap::cut( "I", "E", 0.0 ), set_input_kind( "drive", beat, { "value" } ) ) ) );
  CHEAP_ROW( "p_gamma", "inhibition decays too slowly (tau_syn_in 30 ms): a rhythm below the gamma band, or none", cheap::from_ref( "p_gamma", cheap::set_params( "E", { { "tau_syn_in", 30.0 } } ) ) );
  CHEAP_ROW( "p_gamma", "inhibition decays too fast (tau_syn_in 2 ms): a rhythm above the gamma band, or none", cheap::from_ref( "p_gamma", cheap::set_params( "E", { { "tau_syn_in", 2.0 } } ) ) );
  CHEAP_ROW( "p_gamma", "pyramidal cells with a strong tonic current: clocks at a fast rate", cheap::from_ref( "p_gamma", cheap::set_params( "E", { { "I_e", 400.0 } } ) ) );
  CHEAP_ROW( "p_gamma", "interneurons with a strong tonic current: they fire at their top rate and silence the pyramidal cells", cheap::from_ref( "p_gamma", cheap::set_params( "I", { { "I_e", 400.0 } } ) ) );
  CHEAP_ROW( "p_gamma", "no drive on the interneurons: they are silent until the pyramidal cells fire", cheap::from_ref( "p_gamma", [ = ]( json& c ) {
    json t = json::array();
    for ( auto& x : c[ "inputs" ][ 0 ][ "targets" ] ) if ( x[ "pop" ] != "I" ) t.push_back( x );
    c[ "inputs" ][ 0 ][ "targets" ] = t;
  } ) );
  // a group of five cells on a steady current fires on a clock (nothing in the drive keeps time, so the input rule is met) and sets the time for both groups; the loop between E and I is wired
  // with a token weight (0.02 nS, just above the floor of 0.01), so the wiring tests pass. The checks of the loop (the I>E and the E>I projections switched off in turn) must still see the rhythm.
  auto pacemaker = [ = ]( double I_e, double C_m, double w_to_e, double w_to_i, double w_ei, double w_ie, double drive_w ) -> cheap::Mut {
    return [ = ]( json& c ) {
      json P;
      for ( const auto& pp : c[ "populations" ] ) if ( pp[ "id" ] == "E" ) P = pp;
      P[ "id" ] = "P";
      P[ "n" ] = 5;
      P.erase( "pos" );
      P[ "params" ][ "I_e" ] = I_e;
      if ( C_m > 0 ) P[ "params" ][ "C_m" ] = C_m;
      c[ "populations" ].push_back( P );
      for ( auto& pr : c[ "projections" ] )
      {
        if ( pr[ "pre" ] == "E" && pr[ "post" ] == "I" ) pr[ "synapse" ][ "weight" ] = w_ei;
        if ( pr[ "pre" ] == "I" && pr[ "post" ] == "E" ) pr[ "synapse" ][ "weight" ] = w_ie;
      }
      for ( const auto& [ post, w ] : { std::pair< const char*, double >{ "E", w_to_e }, { "I", w_to_i } } )
        c[ "projections" ].push_back( { { "pre", "P" }, { "post", post }, { "rule", "all_to_all" }, { "synapse", { { "synapse_model", "static_synapse" }, { "weight", w }, { "delay", 1.0 } } } } );
      c[ "inputs" ][ 0 ][ "weight" ] = drive_w;
    };
  };
  CHEAP_ROW_V( "p_gamma", "a pacemaker group (five cells on a steady current, 50 Hz) drives E and I, the loop is a token weight (0.02 nS): the rhythm is not made by the loop", "loop", cheap::from_ref( "p_gamma", pacemaker( 600.0, 0.0, 1.0, 30.0, 0.02, -0.02, 2.5 ) ) );
  CHEAP_ROW_V( "p_gamma", "a pacemaker group drives the interneurons, which inhibit E at full weight, and E excites I with a token weight: the interneurons are not answering E", "loop", cheap::from_ref( "p_gamma", pacemaker( 600.0, 0.0, 0.0, 30.0, 0.02, -5.0, 6.0 ) ) );
  // a sharp rhythm of about 12 Hz (a pacemaker group on a slow membrane): its harmonics reach into the gamma band, its fundamental does not
  CHEAP_ROW_V( "p_gamma", "a sharp 12 Hz rhythm: the harmonics are in the gamma band, the fundamental is not", "gamma band", cheap::from_ref( "p_gamma", pacemaker( 757.0, 2500.0, 1.0, 30.0, 0.02, -0.02, 2.5 ) ) );

  CHEAP_ROW( "p_coincide", "empty bench", cheap::empty( "p_coincide" ) );
  CHEAP_ROW( "p_coincide", "one cell, first-connect weights", cheap::single_cell( "p_coincide" ) );
  CHEAP_ROW( "p_coincide", "reference with every weight 0", cheap::zero_weights( "p_coincide" ) );
  CHEAP_ROW( "p_coincide", "a slow cell (tau_m 50 ms, mean drive as in the reference): silent for both", cheap::from_ref( "p_coincide", cheap::set_params( "D", { { "tau_m", 50.0 } } ) ) );
  CHEAP_ROW( "p_coincide", "a very slow cell (tau_m 100 ms): silent for both", cheap::from_ref( "p_coincide", cheap::set_params( "D", { { "tau_m", 100.0 } } ) ) );
  CHEAP_ROW( "p_coincide", "a high-gain integrator: inputs twice as strong, the cell fires on the rate alone", cheap::from_ref( "p_coincide", cheap::cut( "S", "D", 2.0 ) ) );
  CHEAP_ROW( "p_coincide", "inputs far too strong (x5): rate-matched, it answers both", cheap::from_ref( "p_coincide", cheap::cut( "S", "D", 5.0 ) ) );
  CHEAP_ROW( "p_coincide", "no threshold to speak of (V_th just above rest): it answers any input", cheap::from_ref( "p_coincide", cheap::set_params( "D", { { "V_th", -69.5 } } ) ) );
  CHEAP_ROW( "p_coincide", "a threshold below the mean drive: it fires on asynchronous input", cheap::from_ref( "p_coincide", cheap::set_params( "D", { { "V_th", -62.0 } } ) ) );
  CHEAP_ROW( "p_coincide", "inputs too weak (x0.4): silent for both", cheap::from_ref( "p_coincide", cheap::cut( "S", "D", 0.4 ) ) );
  CHEAP_ROW( "p_coincide", "inhibitory inputs: silent for both", cheap::from_ref( "p_coincide", cheap::cut( "S", "D", -1.0 ) ) );
  CHEAP_ROW( "p_coincide", "slow synapses (tau_syn_ex 50 ms): the cell integrates everything", cheap::from_ref( "p_coincide", cheap::set_params( "D", { { "tau_syn_ex", 50.0 } } ) ) );
  CHEAP_ROW( "p_coincide", "a long memory with strong inputs (tau_m 40 ms, x0.35): the jittered input is as good as the synchronous one", cheap::from_ref( "p_coincide", cheap::both( cheap::set_params( "D", { { "tau_m", 40.0 } } ), cheap::cut( "S", "D", 0.35 ) ) ) );
  CHEAP_ROW_V( "p_coincide", "the sensor feeds the answering cells directly: no relay stage", "relay", cheap::from_ref( "p_coincide", [ = ]( json& c ) { c[ "inputs" ][ 0 ][ "targets" ] = json::array( { { { "pop", "D" } } } ); } ) );
  CHEAP_ROW_V( "p_coincide", "relay cells that select (spiking cells in place of the relays)", "pass", cheap::from_ref( "p_coincide", cheap::set_model( "S", "iaf_psc_exp" ) ) );
  CHEAP_ROW_V( "p_coincide", "too few inputs converge (four relays)", "converge", cheap::from_ref( "p_coincide", [ = ]( json& c ) { c[ "projections" ][ 0 ][ "indegree" ] = 4; } ) );
  CHEAP_ROW_V( "p_coincide", "a rate input in place of the synchrony input", "synchrony", cheap::from_ref( "p_coincide", set_input_kind( "spikes", { { "kind", "poisson" }, { "value", 20.0 } }, { "base_hz" } ) ) );
}

// ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// p_gate (Populations P4). The cheats: a receiver that hears both senders alike (no inhibition, a reference that does not reach the cells, inhibition too weak, too slow or too brief), one that hears
// neither (inhibition far too strong, inputs too weak), one that hears one sender whatever the phase (one-sided wiring, weights that favour one sender, a tonic receiver), senders at phases that do not
// differ or that fall in the same part of the cycle, relays that select, no relay stage, a shared relay stage, a reference that is not a rhythm, inhibition that is fed by the senders and not by the reference.
{
  auto wave_phase = []( const std::string& name, double deg ) -> cheap::Mut {
    return [ = ]( json& c ) {
      for ( auto& i : c[ "inputs" ] )
        if ( i[ "name" ] == name ) i[ "phase" ] = deg;
    };
  };
  auto retarget = []( const std::string& name, const std::string& pop ) -> cheap::Mut {
    return [ = ]( json& c ) {
      for ( auto& i : c[ "inputs" ] )
        if ( i[ "name" ] == name ) i[ "targets" ] = json::array( { { { "pop", pop } } } );
    };
  };
  auto as_poisson = []( const std::string& name, double hz ) -> cheap::Mut {   // the sensor is a plain Poisson input: no wave, no phase
    return [ = ]( json& c ) {
      for ( auto& i : c[ "inputs" ] )
        if ( i[ "name" ] == name )
        {
          for ( const char* k : { "rate", "amplitude", "freq_hz", "phase" } ) i.erase( k );
          i[ "kind" ] = "poisson";
          i[ "value" ] = hz;
        }
    };
  };
  auto proj_ff = []( json& c ) {   // inhibition fed by the senders, not by the reference: the reference is nearly off, the relays drive the inhibitory cells
    for ( auto& i : c[ "inputs" ] )
      if ( i[ "name" ] == "ref" ) i[ "weight" ] = 0.01;
    for ( const char* pre : { "SA", "SB" } )
      c[ "projections" ].push_back( json{ { "pre", pre }, { "post", "G" }, { "rule", "fixed_indegree" }, { "indegree", 50 }, { "synapse", { { "weight", 2.0 }, { "delay", 1.0 } } } } );
  };

  CHEAP_ROW( "p_gate", "empty bench", cheap::empty( "p_gate" ) );
  CHEAP_ROW( "p_gate", "one cell, first-connect weights", cheap::single_cell( "p_gate" ) );
  CHEAP_ROW( "p_gate", "reference with every weight 0", cheap::zero_weights( "p_gate" ) );
  CHEAP_ROW_V( "p_gate", "no inhibition of the receiver (the receiver hears both senders alike)", "inhibit", cheap::from_ref( "p_gate", cheap::cut( "G", "E", 0.0 ) ) );
  // dropped, not tuned away: the receiver with its inhibition at x0.15 (passed on seeds 1, 102, 104) and with a tonic current of 300 pA (passed on every seed) still selects by phase, so they are not cheap circuits
  CHEAP_ROW( "p_gate", "inhibition far too weak (x0.1): it hears both", cheap::from_ref( "p_gate", cheap::cut( "G", "E", 0.1 ) ) );
  CHEAP_ROW( "p_gate", "inhibition far too strong (x6): the receiver is silent", cheap::from_ref( "p_gate", cheap::cut( "G", "E", 6.0 ) ) );
  CHEAP_ROW( "p_gate", "inhibition decays far too slowly (tau_syn_in 50 ms): it does not beat", cheap::from_ref( "p_gate", cheap::set_params( "E", { { "tau_syn_in", 50.0 } } ) ) );
  CHEAP_ROW( "p_gate", "reference does not reach the inhibitory cells", cheap::from_ref( "p_gate", cheap::scale_input( "ref", 0.0 ) ) );
  CHEAP_ROW( "p_gate", "reference too weak to make the inhibitory cells fire (x0.1)", cheap::from_ref( "p_gate", cheap::scale_input( "ref", 0.1 ) ) );
  CHEAP_ROW_V( "p_gate", "reference drives the receiver directly, no inhibition", "directly", cheap::from_ref( "p_gate", cheap::both( retarget( "ref", "E" ), cheap::cut( "G", "E", 0.0 ) ) ) );
  CHEAP_ROW_V( "p_gate", "the receiver does not hear sender b (one-sided wiring)", "sender b", cheap::from_ref( "p_gate", cheap::cut( "SB", "E", 0.0 ) ) );
  CHEAP_ROW_V( "p_gate", "the receiver does not hear sender a (one-sided wiring)", "sender a", cheap::from_ref( "p_gate", cheap::cut( "SA", "E", 0.0 ) ) );
  CHEAP_ROW( "p_gate", "wiring that favours sender a (x2.0 and x0.5): the same sender whatever the phase", cheap::from_ref( "p_gate", cheap::both( cheap::cut( "SA", "E", 2.0 ), cheap::cut( "SB", "E", 0.5 ) ) ) );
  CHEAP_ROW( "p_gate", "wiring that favours sender b (x0.5 and x2.0)", cheap::from_ref( "p_gate", cheap::both( cheap::cut( "SA", "E", 0.5 ), cheap::cut( "SB", "E", 2.0 ) ) ) );
  CHEAP_ROW( "p_gate", "inputs from the senders too weak (x0.4): the receiver is silent", cheap::from_ref( "p_gate", cheap::both( cheap::cut( "SA", "E", 0.4 ), cheap::cut( "SB", "E", 0.4 ) ) ) );
  CHEAP_ROW( "p_gate", "inputs from the senders far too strong (x3): they get through at any phase", cheap::from_ref( "p_gate", cheap::both( cheap::cut( "SA", "E", 3.0 ), cheap::cut( "SB", "E", 3.0 ) ) ) );
  CHEAP_ROW( "p_gate", "both senders at the same phase (90 and 90)", cheap::from_ref( "p_gate", wave_phase( "sb", 90.0 ) ) );
  CHEAP_ROW( "p_gate", "both senders at the same phase (270 and 270)", cheap::from_ref( "p_gate", wave_phase( "sa", 270.0 ) ) );
  CHEAP_ROW( "p_gate", "both senders at the phase of the reference (0 and 0)", cheap::from_ref( "p_gate", cheap::both( wave_phase( "sa", 0.0 ), wave_phase( "sb", 0.0 ) ) ) );
  CHEAP_ROW( "p_gate", "senders half a cycle apart at the wrong phases (0 and 180)", cheap::from_ref( "p_gate", cheap::both( wave_phase( "sa", 0.0 ), wave_phase( "sb", 180.0 ) ) ) );
  CHEAP_ROW( "p_gate", "senders a quarter of a cycle apart (90 and 180)", cheap::from_ref( "p_gate", wave_phase( "sb", 180.0 ) ) );
  CHEAP_ROW_V( "p_gate", "both senders feed the same relay cells", "cells of their own", cheap::from_ref( "p_gate", retarget( "sb", "SA" ) ) );
  CHEAP_ROW_V( "p_gate", "a sender feeds the receiver directly: no relay stage", "relay", cheap::from_ref( "p_gate", retarget( "sa", "E" ) ) );
  CHEAP_ROW_V( "p_gate", "relay cells that select (spiking cells in place of the relays)", "pass", cheap::from_ref( "p_gate", cheap::set_model( "SA", "iaf_psc_exp" ) ) );
  CHEAP_ROW_V( "p_gate", "the reference is a plain Poisson input, not a rhythm", "rhythm", cheap::from_ref( "p_gate", as_poisson( "ref", 300.0 ) ) );
  CHEAP_ROW_V( "p_gate", "the senders are plain Poisson inputs, not rhythms", "rhythm", cheap::from_ref( "p_gate", cheap::both( as_poisson( "sa", 30.0 ), as_poisson( "sb", 30.0 ) ) ) );
  CHEAP_ROW( "p_gate", "inhibition fed by the senders and not by the reference", cheap::from_ref( "p_gate", proj_ff ) );
}
