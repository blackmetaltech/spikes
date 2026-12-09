// cheap-circuit rows (see tasks_cheap_test.cpp for the format). Owner: the Populations chapter (docs/superpowers/specs/2026-12-09-populations-design.md): p_accumulate and p_decide.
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
