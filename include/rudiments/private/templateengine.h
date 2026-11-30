// Copyright (c) David Muse
// See the COPYING file for more information

		templateengine(templateengine &t) {};
		templateengine	&operator=(templateengine &t) { return *this; };

	private:
		bool	parse(bool justvariables,
					output *out,
					const char *block,
					uint64_t blocklength,
					blockparser *blockparsers,
					dictionary< const char *,
							const char * > *vars);
		void	replaceVariable(output *out,
					char **buffer,
					const char *endptr,
					dictionary< const char *,
							const char * > *vars,
					bool escq, bool escdq);
		bool	getBlockName(char **buffer,
					const char *endptr,
					stringbuffer *blockname,
					dictionary< const char *,
							const char * > *vars);
		bool	getBlockLength(const char *blockname,
					char **buffer,
					const char *endptr,
					uint64_t *blocklength);
		bool	getIncludeFileName(char **buffer,
					const char *endptr,
					stringbuffer *filename,
					dictionary< const char *,
							const char * > *vars);
		bool	getName(char **buffer,
					const char *endptr,
					stringbuffer *name,
					dictionary< const char *,
							const char * > *vars,
					const char *end,
					uint16_t endlen);
		bool	parseBlock(output *out,
					const char *blockname,
					const char *block,
					uint64_t blocklength,
					blockparser *blockparsers,
					dictionary< const char *,
							const char * > *vars);

		templateengineprivate	*pvt;
